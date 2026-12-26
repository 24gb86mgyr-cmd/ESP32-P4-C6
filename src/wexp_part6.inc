                serialText("\r\033[2K");serialAtLineStart=true;
                serialPrompt();serialText(displayInput());
            }
        }else if(c==8||c==127){
            if(serialbuf.length()){serialbuf.remove(serialbuf.length()-1);serialText("\b \b");}
        }else if(c==9||(c>=32&&c<=126)){
            if(serialbuf.length()<512){
                serialbuf+=(char)(c==9?' ':c);
                serialText(displayInput().substring(serialbuf.length()-1));
            }else serialOverflow=true;
        }
    }
    delay(5);
}
