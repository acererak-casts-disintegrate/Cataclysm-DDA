# Lua 5.4.9 (vendored)

This folder contains the unmodified Lua 5.4.9 C library sources from
<https://www.lua.org/ftp/lua-5.4.9.tar.gz>.

- Archive SHA-256: `2335b6c582a52654f94612bf10d2f4672805d05329aa6568b1d8cd9e5c6fb8e6`
- Excluded front ends: `lua.c` and `luac.c` (only the embeddable library is shipped)
- Compiled as C++17 (using Lua's native C++ exception `LUAI_THROW`/`LUAI_TRY`) when `CATA_LUA=1` (default) and omitted when `CATA_LUA=0`.

See `LICENSE.md` for Lua's MIT-style license notice.
