# Vendored Lua

Sources of **Lua 5.5.1** (github.com/lua/lua, commit bd1578b) vendored
verbatim, minus the standalone interpreter (`lua.c`), the unity-build demo
(`onelua.c`) and the internal test harness (`ltests.*`).

License: MIT-style (see the copyright header in every file):

> Copyright (C) 1994-2026 Lua.org, PUC-Rio.
>
> Permission is hereby given, free of charge, to any person obtaining a copy
> of this software and associated documentation files (the "Software"), to
> deal in the Software without restriction, including without limitation the
> rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
> sell copies of the Software, and to permit persons to whom the Software is
> furnished to do so, subject to the following conditions:
>
> The above copyright notice and this permission notice shall be included in
> all copies or substantial portions of the Software.
>
> THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
> IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
> FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
> AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
> LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
> FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
> IN THE SOFTWARE.

Upgrading: replace the `*.c`/`*.h` files from a newer Lua release and update
the version above. The build picks up whatever is in this directory.
