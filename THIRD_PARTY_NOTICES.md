# Third-party notices

## Faust libraries: `co.xfer_ott` (model of Xfer OTT 1.3.1)
- **What is used:** OTTer's "OTT Model" engine (`Source/dsp/OttModel.h`) and the reference transcription in `tests/OTTerTests.cpp` use the fitted constants and control laws of `co.xfer_ott`. No Faust code is compiled into OTTer; both files are independent C++ implementations.
- **Source:** `compressors.lib` from https://github.com/grame-cncm/faustlibraries, revision `c0af057525166fea01a83c8b86e2079a450edee2` (2026-12-09).
- **Author and licence:** David Braun. The licence is MIT, as declared in the source (`declare xfer_ott license "MIT"`).

```
MIT License

Copyright (c) David Braun

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

The model is not affiliated with or endorsed by Xfer Records, and neither is OTTer. "OTT" is Xfer Records' product name, used here only to describe compatibility.

## JUCE 8.0.4
- **What it is:** a git submodule at `JUCE/`.
- **Licence:** JUCE 8 is dual-licensed, AGPLv3 or a commercial JUCE licence; see `JUCE/LICENSE.md`.
- **What this means:** distributing OTTer binaries requires either releasing OTTer's source under AGPLv3 or holding a JUCE licence that covers the release (the free Starter tier has a revenue limit). This choice is the owner's and has not been made yet.
