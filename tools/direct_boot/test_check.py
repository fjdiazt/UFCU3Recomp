import tempfile
import unittest
from pathlib import Path
from check import verify, verify_build

LOG = """[direct] request
[direct] load
[direct] setup 3 301 303 -1 -1 1 0 20
[direct] clock -1 0 0 1 -1 -1
[direct] clock -1 0 0 2 -1 -1
[direct] clock -1 0 0 3 -1 -1
[direct] bell 32.08 0 0 301 303
"""

class Boot(unittest.TestCase):
    def test_direct(self):
        verify(LOG, 301, 303)
        with self.assertRaises(ValueError):
            verify("input_script: 2 events from test\n" + LOG, 301, 303)
        for a,b in [('301 303','303 301'),('301 303 -1','301 303 0'),
                    ('0 0 301 303','1 0 301 303'),('0 0 301 303','0 1 301 303'),
                    ('0 0 301 303','301 303'),('3 -1 -1\n[direct] bell','1 -1 -1\n[direct] bell'),
                    ('load','reject no profile'),('bell','missing')]:
            with self.subTest(a=a,b=b), self.assertRaises(ValueError):
                verify(LOG.replace(a,b),301,303)

    def test_mixed_build(self):
        with tempfile.TemporaryDirectory() as d:
            (Path(d)/'ufc3.exe').write_bytes(b'wrong')
            with self.assertRaises(ValueError):
                verify_build(Path(d), {'ufc3.exe':'0'*64})
