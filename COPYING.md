# Licences

NXEfix is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free
Software Foundation, either version 2 of the License, or (at your option) any later version (**GPL-2.0-or-later**, see [LICENSE](LICENSE)).
It comes without any warranty. Copyright 2026 GOffrier-DEV.

Additional permission: you may link NXEfix with the libraries of Microsoft's Xbox 360 SDK (such as xapilib, xnet and libcmt) and pass on the result. The
licence doesn't cover those libraries themselves.

## Parts by others

| Part | Where | Licence |
|---|---|---|
| [lib360disc](https://github.com/GOffrier-DEV/lib360disc) | `cdrip.xex`; `deps/lib360disc` | GPL-2.0-or-later |
| [FFmpeg](https://ffmpeg.org) 9.1, FLAC and Opus decoders | `NXEfix.xex`; `codec/obj` | LGPL-2.1-or-later |
| FFmpeg 9.1, FLAC encoder, writers, resampler | `cdrip.xex` | LGPL-2.1-or-later |
| [libopus](https://opus-codec.org) 1.6.1 | `cdrip.xex` | BSD, three clauses |
| [BearSSL](https://www.bearssl.org) | `cdrip.xex`, `unity.xex` | MIT |
| [picolibc](https://github.com/picolibc/picolibc) | `cdrip.xex` | BSD style |
| libc++ (LLVM), templates | `cdrip.xex` | Apache-2.0 with LLVM exceptions |
| [XUIHelper](https://github.com/SGCSam/XUIHelper) | only `guide/xuihelper.patch` and `guide/9199-XuiElements.xml`, tools that are in no release | GPL-3.0, see `guide/XUIHelper-LICENSE.txt` |

The texts are in `cdrip/licenses` and `codec/licenses`; `cdrip/NOTICE.txt` has the versions and how to link `cdrip.xex` again with another FFmpeg.

Microsoft's files, such as the dashboard and the Guide, are neither in this repository nor in its releases.
