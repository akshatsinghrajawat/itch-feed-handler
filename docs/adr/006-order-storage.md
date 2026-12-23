# ADR-006: Where orders live

2026-12-23

Orders sit in one pool allocated at startup. A node is 24 bytes: price, shares, previous, next and level as 32 bit indices, the stock locate and the side. The free list runs through the nodes. Each price level holds the head and tail of its queue, which is in reference order (ADR-017), and removing from the middle costs the same as from the front.

The reference number isn't in the node. It is kept in a second array beside the pool, where an add reads it to find its place in the queue and the comparison with the reference book reads all of it. With it in the node the node would be 32 bytes. I haven't measured which costs less.

Keeping only a share total per level would be smaller and faster, and would lose who is first in line.

Debug builds keep a live flag per node and assert on an index that outlived it. A generation number in the handle would need the table and the links to carry it too, so I didn't add one. Release checks nothing.

The MPID isn't stored, since the book never uses it. To be revisited once I have measured the fast book.
