# Ecology and equipment

The high byte of a site's coordinates doubles as the signed latitude used
by the terrain routines. Site byte 27 is construction progress before the
windtrap is built and water afterwards.

| Address | Work |
| --- | --- |
| 163F0 | Add one water plus one per pair of nearby fresh terrain cells, up to 250. |
| 165B6 | Advance the shift register 70 times a day, ageing the sampled vegetation. |
| 1767D | Produce sixteen bulbs on a counter wrap at the nursery at 07C8h. |
| 17693 | Start a planted area with radius four, removing spice. Subsequent growth costs twelve water and shifts the centre north. |
| 17711 | Advance windtrap construction with morale, skill and manpower. On completion, start with five water and assign ecology. |

Equipment orders use the low job nibble to choose harvesters and
ornithopters, weapons, or bulbs. The search first checks unallocated
local stock. Remote searches (17F90) discount villages after applying
the range limit. Another troop already bound for the same item reserves
one unit. A successful arrival at the supply site (1841F) takes one unit
and sends the troop home without joining the local roster.

The native test exercises construction, planting, water depletion, refill,
collection and nursery production. Separate Unicorn runs of the supplied
DOS executable matched all 4705 saved state bytes and 50681 map bytes after
completing a windtrap, first planting, expanding the planted area and
producing bulbs. Equipment negotiation and long-term terrain evolution
were outside that comparison.
