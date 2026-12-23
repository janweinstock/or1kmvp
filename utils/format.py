#!/usr/bin/env python3

##############################################################################
#                                                                            #
# Copyright 2026 Jan Henrik Weinstock                                        #
#                                                                            #
# Licensed under the Apache License, Version 2.0 (the "License");            #
# you may not use this file except in compliance with the License.           #
# You may obtain a copy of the License at                                    #
#                                                                            #
#     http://www.apache.org/licenses/LICENSE-2.0                             #
#                                                                            #
# Unless required by applicable law or agreed to in writing, software        #
# distributed under the License is distributed on an "AS IS" BASIS,          #
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.   #
# See the License for the specific language governing permissions and        #
# limitations under the License.                                             #
#                                                                            #
##############################################################################


import os
import sys
import subprocess
import platform
import tempfile
from pathlib import Path

home = Path(__file__).resolve().parents[1]
ext = '.exe' if platform.system() == 'Windows' else ''
arch = platform.machine().lower()
formatter = home / 'cmake' / 'Tools' / platform.system()\
            / f'clang-format-22.{arch}{ext}'
srcdirs = [home / "src", home / "test"]

with tempfile.NamedTemporaryFile(mode='w+', delete=False) as temp:
    temp_path = temp.name
    for dir in srcdirs:
        for ext in ('*.h', '*.cpp'):
            for file in dir.rglob(ext):
                if 'googletest' not in str(file):
                    temp.write(f"{str(file)}\n")
    temp.close()
    r = subprocess.run([formatter, '--Wno-error=unknown', '--Werror',\
                        f'--files={temp_path}'] + sys.argv[1:])
    os.remove(temp_path)
    sys.exit(r.returncode)
