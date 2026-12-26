# Third-party notices

The native runner and build scaffold derive from ps3recomp templates; the runtime patch modifies ps3recomp. Both are distributed under its MIT license. Preserve this notice when redistributing those portions.

Upstream: https://github.com/sp00nznet/ps3recomp

## pl_mpeg

`native/third_party/pl_mpeg/pl_mpeg.h` -- MPEG-1 video decoder by Dominic Szablewski (phoboslab),
https://github.com/phoboslab/pl_mpeg, MIT license (see the header of that file).

## Dear ImGui

`launcher/third_party/imgui/` -- Dear ImGui 1.91.9 by Omar Cornut,
https://github.com/ocornut/imgui, MIT license (see `launcher/third_party/imgui/LICENSE.txt`).

## EB Garamond

`launcher/assets/fonts/EBGaramond-Medium.ttf` and `EBGaramond-SemiBold.ttf`, also embedded in
`ImabikisoLauncher.exe` -- Copyright 2017 The EB Garamond Project Authors,
https://github.com/octaviopardo/EBGaramond12, SIL Open Font License 1.1 (see
`launcher/assets/fonts/EBGaramond-OFL.txt`). Modified: reduced to the Latin characters the launcher uses,
without layout features. The font declares no reserved font name.

## RPCS3

Not included. The launcher downloads one official build from https://github.com/RPCS3 when the game is
installed, uses it once and deletes it. RPCS3 is free software under the GNU GPL version 2.

## ps3recomp license

MIT License

Copyright (c) 2026 Ned Heller / sp00nznet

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
