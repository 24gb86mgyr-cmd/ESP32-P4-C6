// A1 server: single TLS 1.2 PSK connection, no plaintext command endpoint.
// No secrets committed. A local build header is required to enable this code.
#include "UplinkServer.h"
#include <Arduino.h>
#if __has_include("UplinkLocal.h")
#include "UplinkLocal.h"
#define NH_UPLINK_CONFIGURED 1
#else
#define NH_UPLINK_CONFIGURED 0
#endif

#if NH_UPLINK_CONFIGURED
#include "UplinkEndpoint.h"
#include "UplinkServerMailbox.h"
#include <WiFi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <lwip/sockets.h>
#include <fcntl.h>
#include <errno.h>
#include <mbedtls/ssl.h>
#include <mbedtls/ssl_ciphersuites.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include "bootloader_random.h"
#include "esp_random.h"
#include <cstring>

#if !defined(MBEDTLS_KEY_EXCHANGE_PSK_ENABLED) || !defined(MBEDTLS_SSL_PROTO_TLS1_2) || !defined(MBEDTLS_SSL_SRV_C) || !defined(MBEDTLS_GCM_C)
#error "A1 requires target mbedTLS TLS 1.2 PSK server and AES-GCM support; never enable plaintext fallback."
#endif

namespace {
using namespace NHUplink;
using namespace NHLink;
constexpr uint16_t Port=7443;
constexpr char Identity[]="nh-adv-a1";
constexpr uint32_t HandshakeMs=10000, PairingMs=20000, WriteMs=2000, PartialMs=3000;
static_assert(sizeof NH_UPLINK_PSK==32,"Use a locally provisioned random 256-bit A1 PSK");
ServerMailbox mailbox;
mbedtls_ctr_drbg_context rng;
bool hardwareEntropy=false; // setup only, then never changed while worker runs
bool available=false, previousArm=false;
uint64_t nextSession=0;
TaskHandle_t workerTask=nullptr;

int earlyEntropy(void*,unsigned char* out,size_t n) {
    // P4 uses a hosted radio; do not assume C6 provides P4 RNG entropy.
    // If DRBG ever requests a reseed after the early boot window, fail closed.
    if (!hardwareEntropy) return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
    esp_fill_random(out,n);return 0;
}
bool elapsed(uint32_t start,uint32_t timeout){return uint32_t(millis()-start)>=timeout;}
bool live(){const auto s=mailbox.snapshot().phase;return s!=ServerPhase::Closing && s!=ServerPhase::Closed && s!=ServerPhase::Idle;}
void idleDelay(){vTaskDelay(pdMS_TO_TICKS(10) ? pdMS_TO_TICKS(10) : 1);}
struct Fd {
    int n=-1;
    Fd()=default; explicit Fd(int fd):n(fd){}
    ~Fd(){closeNow();}
    Fd(const Fd&)=delete;
    Fd& operator=(const Fd&)=delete;
    void closeNow(){if(n>=0){::shutdown(n,SHUT_RDWR);::close(n);n=-1;}}
};
bool nonblocking(int fd){int flags=fcntl(fd,F_GETFL,0);return flags>=0 && fcntl(fd,F_SETFL,flags|O_NONBLOCK)==0;}
bool again(){return errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR;}
struct Tls {
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config conf;
    int fd;
    explicit Tls(int descriptor):fd(descriptor) {
        mbedtls_ssl_init(&ssl);mbedtls_ssl_config_init(&conf);
    }
    ~Tls(){mbedtls_ssl_free(&ssl);mbedtls_ssl_config_free(&conf);}
    static int tx(void*ctx,const unsigned char*p,size_t n){
        const auto f=static_cast<Tls*>(ctx)->fd;
        const int r=::send(f,p,n,0);
        return r<0?(again()?MBEDTLS_ERR_SSL_WANT_WRITE:MBEDTLS_ERR_SSL_INTERNAL_ERROR):r;
    }
    static int rx(void*ctx,unsigned char*p,size_t n){
        const auto f=static_cast<Tls*>(ctx)->fd;
        const int r=::recv(f,p,n,0);
        return r<0?(again()?MBEDTLS_ERR_SSL_WANT_READ:MBEDTLS_ERR_SSL_INTERNAL_ERROR):r;
    }
    bool start(){
        if(mbedtls_ssl_config_defaults(&conf,MBEDTLS_SSL_IS_SERVER,MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT))return false;
        mbedtls_ssl_conf_min_tls_version(&conf,MBEDTLS_SSL_VERSION_TLS1_2);
        mbedtls_ssl_conf_max_tls_version(&conf,MBEDTLS_SSL_VERSION_TLS1_2);
        static const int suites[]={MBEDTLS_TLS_PSK_WITH_AES_128_GCM_SHA256,0};
        mbedtls_ssl_conf_ciphersuites(&conf,suites);
#ifdef MBEDTLS_SSL_RENEGOTIATION
        mbedtls_ssl_conf_renegotiation(&conf,MBEDTLS_SSL_RENEGOTIATION_DISABLED);
#endif
        mbedtls_ssl_conf_rng(&conf,mbedtls_ctr_drbg_random,&rng);
        if(mbedtls_ssl_conf_psk(&conf,NH_UPLINK_PSK,sizeof NH_UPLINK_PSK,
             reinterpret_cast<const unsigned char*>(Identity),sizeof Identity-1))return false;
        if(mbedtls_ssl_setup(&ssl,&conf))return false;
        mbedtls_ssl_set_bio(&ssl,this,tx,rx,nullptr);
        const uint32_t start=millis();
        while(live()&&!elapsed(start,HandshakeMs)){
            int r=mbedtls_ssl_handshake(&ssl);
            if(!r)return live();
            if(r!=MBEDTLS_ERR_SSL_WANT_READ&&r!=MBEDTLS_ERR_SSL_WANT_WRITE)return false;
            idleDelay();
        }
        return false;
    }
    // Return 0 for WANT_READ/WRITE, -1 for fatal/EOF. A partial record is
    // accumulated by the canonical RecordReader, never rescanned.
    int read(uint8_t* data,size_t n){
        const int r=mbedtls_ssl_read(&ssl,data,n);
        if(r==MBEDTLS_ERR_SSL_WANT_READ||r==MBEDTLS_ERR_SSL_WANT_WRITE)return 0;
        return r>0?r:-1;
    }
    bool sendRecord(const Record& r){
        uint8_t bytes[RecordSize]{};
        if(!encodeRecord(r,bytes,sizeof bytes))return false;
        size_t off=0;const uint32_t start=millis();
        while(off<sizeof bytes&&live()&&!elapsed(start,WriteMs)){
            const int n=mbedtls_ssl_write(&ssl,bytes+off,sizeof bytes-off);
            if(n>0){off+=size_t(n);continue;}
            if(n!=MBEDTLS_ERR_SSL_WANT_READ&&n!=MBEDTLS_ERR_SSL_WANT_WRITE)return false;
            idleDelay();
        }
        return off==sizeof bytes&&live();
    }
};
bool generate(uint64_t& id,uint32_t& comparison){
    // Random boot start + monotonic per-boot IDs. Never wrap or resume a session.
    if(!nextSession||nextSession==UINT64_MAX)return false;
    id=nextSession++;
    uint32_t raw=0;
    if(mbedtls_ctr_drbg_random(&rng,reinterpret_cast<unsigned char*>(&raw),sizeof raw))return false;
    comparison=raw%1000000u; // display comparison only; not a credential
    return true;
}
void runConnection(uint32_t ip){
    Fd listener(::socket(AF_INET,SOCK_STREAM,IPPROTO_TCP));
    if(listener.n<0||!nonblocking(listener.n))return;
    int yes=1;
    (void)setsockopt(listener.n,SOL_SOCKET,SO_REUSEADDR,&yes,sizeof yes);
    sockaddr_in address{};address.sin_family=AF_INET;address.sin_port=htons(Port);address.sin_addr.s_addr=ip;
    if(::bind(listener.n,reinterpret_cast<sockaddr*>(&address),sizeof address)||::listen(listener.n,1))return;
    Fd peer;
    const uint32_t listenAt=millis();
    while(live()&&!elapsed(listenAt,30000)){
        peer.n=::accept(listener.n,nullptr,nullptr);
        if(peer.n>=0)break;
        if(!again())return;
        idleDelay();
    }
    if(peer.n<0||!live()||!nonblocking(peer.n))return;
    listener.closeNow(); // one connection per explicit arm
    Tls tls(peer.n);
    // Invalidate input before the potentially slower TLS/socket destruction.
    struct CancelBeforeClose { ~CancelBeforeClose(){mailbox.cancel();} } cancelBeforeClose;
    if(!tls.start())return;
    uint64_t session=0;uint32_t comparison=0;
    if(!generate(session,comparison)||!mailbox.publishOffer(session,comparison))return;
    const uint32_t offerAt=millis();
    // Wait for foreground to consume local arm before emitting OFFER.
    while(live()&&mailbox.snapshot().phase==ServerPhase::Offered&&!elapsed(offerAt,1000))idleDelay();
    auto phase=mailbox.snapshot().phase;
    if(phase!=ServerPhase::Pending&&phase!=ServerPhase::Approved)return;
    Record offer{};offer.kind=RecordKind::Offer;offer.session=session;offer.comparison=comparison;
    if(!tls.sendRecord(offer))return;
    uint8_t buf[64]{};
    // ANY application bytes before full READY are rejected, including partial INPUT.
    while(live()&&!elapsed(offerAt,PairingMs)){
        if(tls.read(buf,sizeof buf)!=0)return;
        if(mailbox.snapshot().phase==ServerPhase::Approved)break;
        idleDelay();
    }
    if(mailbox.snapshot().phase!=ServerPhase::Approved||elapsed(offerAt,PairingMs))return;
    Record ready{};ready.kind=RecordKind::Ready;ready.session=session;
    if(!tls.sendRecord(ready)||!mailbox.readySent(session))return;
    RecordReader reader;
    uint32_t partialAt=0,lastValid=millis();
    bool partial=false;
    while(live()&&!elapsed(lastValid,15000)){
        if(partial&&elapsed(partialAt,PartialMs))return;
        const int n=tls.read(buf,sizeof buf);
        if(n<0)return;
        if(n==0){idleDelay();continue;}
        Record batch[4]{};
        unsigned count=0;
        for(int i=0;i<n;++i){
            if(!live())return;
            if(reader.boundary()){partial=true;partialAt=millis();}
            Record r{};const auto result=reader.push(buf[i],r);
            if(result==RecordRead::Fault)return;
            if(result==RecordRead::Incomplete)continue;
            partial=false;
            if(r.session!=session||!from(r.kind,Sender::ADV)||r.kind==RecordKind::End)return;
            if(count>=4)return;
            batch[count++]=r;
        }
        if(count&&!mailbox.pushBatch(batch,count))return;
        if(count)lastValid=millis();
        // Bounded mirror egress, subordinate to keyboard traffic: while any
        // inbound input is waiting, mirror rows wait a cycle. Never a reason to
        // drop input, and never retried after a close.
        for(unsigned i=0;i<4&&!mailbox.queued();++i){
            Record row{};
            uint32_t epoch=0;
            if(!mailbox.popDisplay(row, epoch))break;
            // A row already popped is dropped if mirror revocation moved the
            // epoch. A row inside sendRecord cannot be recalled.
            if(!mailbox.displayLive(epoch))break;
            if(!tls.sendRecord(row))return;
        }
        // Yield after each chunk, even on a continuously readable peer.
        idleDelay();
    }
}
void worker(void*){
    for(;;){
        uint32_t ip=0;
        if(mailbox.claim(ip)){
            runConnection(ip); // RAII closes peer/listener and TLS before ack
            mailbox.workerClosed();
        }else if(mailbox.snapshot().phase==ServerPhase::Closing){
            // Cancelled before claim; no sockets were created.
            mailbox.workerClosed();
        }
        idleDelay();
    }
}
void revoke(uint64_t session){
    mailbox.cancel();
    if(session)nhUplinkTransportFault(session);
}
}
void nhUplinkServerBegin(){
    if(available)return;
    // Must run at start of setup before Wi-Fi, display/ADC or radio init.
    mbedtls_ctr_drbg_init(&rng);
    static const unsigned char personal[]="NH-P4-A1-boot";
    bootloader_random_enable();hardwareEntropy=true;
    const int rc=mbedtls_ctr_drbg_seed(&rng,earlyEntropy,nullptr,personal,sizeof personal-1);
    hardwareEntropy=false;bootloader_random_disable();
    if(rc||mbedtls_ctr_drbg_random(&rng,reinterpret_cast<unsigned char*>(&nextSession),sizeof nextSession)||!nextSession||nextSession==UINT64_MAX){
        mbedtls_ctr_drbg_free(&rng);return;
    }
    if(xTaskCreate(worker,"nhUplink",12288,nullptr,1,&workerTask)!=pdPASS){mbedtls_ctr_drbg_free(&rng);return;}
    available=true;
}
void nhUplinkServerCancel(){if(available)mailbox.cancel();}
void nhUplinkServerPump(){
    if(!available)return;
    auto s=mailbox.snapshot();
    if(s.phase==ServerPhase::Closing||s.phase==ServerPhase::Closed){
        if(s.session)nhUplinkTransportFault(s.session);
        if(s.phase==ServerPhase::Closed)mailbox.acknowledgeClosed();
    }
    const bool armed=nhUplinkPairingArmed();
    uint32_t ip=0;
    if(armed||s.phase!=ServerPhase::Idle){
        if(WiFi.status()==WL_CONNECTED)ip=uint32_t(WiFi.localIP());
    }
    // One attempt per physical arming edge; cancelled or failed attempts
    // require cancel/re-arm, never a background reconnect.
    if(armed&&!previousArm&&ip)mailbox.request(ip);
    previousArm=armed;
    if(s.phase!=ServerPhase::Idle&&s.phase!=ServerPhase::Closed&&s.phase!=ServerPhase::Closing&&
       (!ip||ip!=s.address)){revoke(s.session);return;}
    s=mailbox.snapshot();
    if(s.phase==ServerPhase::Requested||s.phase==ServerPhase::Authenticating){
        if(!armed)revoke(s.session);
        return;
    }
    if(s.phase==ServerPhase::Offered){
        if(!armed||!nhUplinkOfferVerified(s.session,s.comparison)||!mailbox.acceptOffer(s.session)){revoke(s.session);return;}
        // Consuming arm must be observed before any subsequent physical re-arm.
        previousArm=false;
        return;
    }
    if(s.phase==ServerPhase::Pending||s.phase==ServerPhase::Approved||s.phase==ServerPhase::Active){
        if(nhUplinkSession()!=s.session){revoke(s.session);return;}
        if(s.phase==ServerPhase::Pending&&nhUplinkState()==SessionState::Active){
            if(!mailbox.approve(s.session))revoke(s.session);
            return;
        }
        if(s.phase!=ServerPhase::Active)return;
        if(nhUplinkState()!=SessionState::Active){revoke(s.session);return;}
        // One input per foreground cycle; the existing adapter drains its own
        // queue and owns all editing/submit operations. No duplicate parser.
        Record r{};
        if(mailbox.pop(r)){
            if(r.kind==RecordKind::Heartbeat){
                if(!nhUplinkHeartbeatVerified(s.session))revoke(s.session);
            }else if(r.kind==RecordKind::Input){
                uint8_t bytes[WireSize]{};
                if(!encode(r.event,bytes,sizeof bytes)||nhUplinkReceiveVerified(s.session,bytes,sizeof bytes)!=InputResult::Accepted)revoke(s.session);
            }else if(r.kind==RecordKind::Nav){
                // Navigation is applied by the foreground adapter and is
                // authorized by the control session, so a remote view change
                // releases the editor without ending the session.
                if(!nhUplinkNavVerified(s.session,r.nav))revoke(s.session);
            }else revoke(s.session);
        }
    }
}
bool nhUplinkServerPushDisplay(const NHLink::Display& row){
    if(!available)return false;
    const auto s=mailbox.snapshot();
    if(s.phase!=ServerPhase::Active||!s.session)return false;
    Record r{};r.kind=RecordKind::Display;r.session=s.session;r.display=row;
    return mailbox.pushDisplay(r);
}
void nhUplinkServerRevokeDisplay(){if(available)mailbox.revokeDisplay();}
bool nhUplinkServerAvailable(){return available;}
void nhUplinkServerBeforeDrain(){
    if(!available)return;
    const auto s=mailbox.snapshot();
    if(s.phase==ServerPhase::Closing||s.phase==ServerPhase::Closed){
        if(s.session)nhUplinkTransportFault(s.session);
    }
}
#else
void nhUplinkServerBegin(){}
void nhUplinkServerPump(){}
void nhUplinkServerCancel(){}
bool nhUplinkServerPushDisplay(const NHLink::Display&){return false;}
void nhUplinkServerRevokeDisplay(){}
bool nhUplinkServerAvailable(){return false;}
void nhUplinkServerBeforeDrain(){}
#endif
