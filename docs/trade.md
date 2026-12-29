# Smuggler trade

The six 17-byte merchant records start at DS 10D8h. Their first byte
identifies the region of a village of type 21h. Offsets 4 through 8
hold quantities and offsets 9 through 13 store half prices. The high
bit of a price permits daily restocking after Paul's first visit.

| DOS address | Native operation |
| --- | --- |
| 12318, 1235F | Select the local merchant, populate dialogue variables and choose the initial inventory cursor. |
| 12388 | Actor 13 action 8 advances the story to at least 60 and quotes the next stocked item. |
| 12453, 123D5 | Bargain. A concession subtracts the integer part of one eighth of the price. |
| 12432 | Decline. One roll in eight changes the response into another negotiation. |
| 1241A, 123E6 | Accept. Move one item to village stock and add the price to the balance due. |
| 12253 | Choose the oldest unhandled debt for actor 3, falling back to round-robin selection. |
| 12517, 12534, 12548 | Settle a debt from stored spice or mark the response in the merchant record. |

The test runs the original dialogue conditions at village 081Ch with
seed 42. Two concessions reduce the ornithopter price from 180 to 158
and then to 139. At 194C3 the merchant returns to group 104 with
repeat mask 20h. After a purchase, press Escape to leave or continue
the conversation for another offer.

[The DOS comparison](../tools/check_campaign.py) checks the cursor,
group and mask on seven selections, including the offer after the sale.
It compares all 4,705 world bytes and the masked random state for
256 visits and offers and 666 replies. The fixture varies stock, prices,
patience, debt, previous visits and the day counter. It uses a single
village at stage 60 and stops before the reply closes the menu.
[The native test](../tests/trade.c) also checks the later repayment
and its effect on daily spice accounting.
