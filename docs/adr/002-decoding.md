# ADR-002: Reading fields

2026-12-07

I read every field at an explicit offset and build the value byte by byte with shifts.

The other way is a packed struct per message and a `reinterpret_cast` on the buffer. Messages start wherever the previous frame ended, so fields are misaligned, the cast breaks the aliasing rules because no such struct object lives there, and the fields would still need a byte swap. The 6-byte timestamp has no matching integer type either.

`memcpy` into an integer followed by a byte swap would also be correct. I went with shifts because one pattern covers 2, 4, 6 and 8 bytes and doesn't depend on the host's byte order.

Nothing measured. If the decode benchmark shows these reads matter, I'll look at what the compiler emits and come back to this.
