import importlib.util
from pathlib import Path
import unittest
ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('wire_nh_features',ROOT/'tools/wire_nh_features.py')
module=importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)
def original(name,pairs):
    s=(ROOT/'src'/name).read_text()
    for before,after in reversed(pairs):s=s.replace(after,before,1)
    return s
class WireTests(unittest.TestCase):
    def setUp(self):
        self.source=original('main.cpp',module.WIRING)
        self.shell=original('NhShell.cpp',module.SHELL_WIRING)
    def check_exact(self,source,pairs,fn):
        wired=fn(source)
        self.assertNotEqual(wired,source)
        self.assertEqual(fn(wired),wired)
        for before,after in reversed(pairs):
            self.assertEqual(wired.count(after),1)
            wired=wired.replace(after,before,1)
        self.assertEqual(wired,source)
    def test_exact_hooks_and_idempotence(self):
        self.check_exact(self.source,module.WIRING,module.wire)
        self.check_exact(self.shell,module.SHELL_WIRING,module.wire_shell)
        self.assertEqual(module.wire(self.source).count('lvgl_glue_handler();'),1)
    def test_refuse_stub(self):
        with self.assertRaises(ValueError):module.wire('void setup(){}')
        with self.assertRaises(ValueError):module.wire_shell('void setup(){}')
    def test_refuse_partial(self):
        for source,pairs,fn in [(self.source,module.WIRING,module.wire),(self.shell,module.SHELL_WIRING,module.wire_shell)]:
            before,after=pairs[0]
            with self.assertRaises(ValueError):fn(source.replace(before,after,1))
    def test_refuse_ambiguous(self):
        with self.assertRaises(ValueError):module.wire(self.source+'\n'+module.WIRING[0][0])
        with self.assertRaises(ValueError):module.wire_shell(self.shell+'\n'+module.SHELL_WIRING[0][0])
if __name__=='__main__': unittest.main()
