# ADR-004: Bad input

2026-12-07

Every message type has one fixed length, and BinaryFILE puts a length in front of each message. The two can disagree, and a file can also stop halfway through a frame.

Before I read any field, I check the frame's length against a table of expected lengths. A wrong length or an unknown type gets counted and skipped using the prefix. A prefix bigger than what is left in the buffer is counted as truncated. Nothing reads past the end of the buffer.

The shortcut would be to trust the feed and read fields straight off the pointer. It's less code, but a decoder that reads out of bounds on a damaged file isn't something I want to put my name on. The lengths are in docs/spec.md, and the table gets one test per type in M1.
