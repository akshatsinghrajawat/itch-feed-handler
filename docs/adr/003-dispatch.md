# ADR-003: Handing messages to the caller

2026-12-08

`dispatch` switches on the type byte, checks the length, decodes into a plain struct and calls `handler.on()` with it. The handler is a template parameter, so every call is resolved at compile time. A book, a dump tool and a test each write their own handler with one overload per message.

A handler that forgets a message type doesn't compile. I want that: a book that silently ignores U would look fine for a while.

I looked at three other shapes. A base class with virtual functions adds an indirect call per message and I have no need to pick the handler at run time. A table of function pointers indexed by the type byte has the same indirect call. Returning a `std::variant` from the decoder means building the variant and then branching on it a second time.

Nothing measured. The decode benchmark is where I'd find out whether the switch matters.
