# Harkonnen attacks and combat

## Scheduled attack

At phase 4 the original routine at 11F64 checks story stage, time since
the stage-44 timestamp, parity of the simulation day and the recent-battle
flag. It rotates the event word at DS 0000. Carry triggers a search at
12017. Hidden sites, existing battles and sites with protected troops
are excluded. The search prefers lower signed latitudes and consults the
two closest fort records from 15274. The source needs at least one
hostile troop and no active opposing fighters.

Up to two groups move directly to the village. The site gains flag 02h.
183FD changes eligible allied troops to job 6 and blocks prospectors.
12 or 13 is queued as a location alert, depending on the prospectors'
location. Arriving at an enemy site uses the same engagement logic.

## Resolution

The simulation calls 1739E for each fighting troop. 133BE sums troop
strengths and stores the ratio byte at 009Ch. The comparison uses an
unsigned random byte, including when the ratio was negated. 1758D scales
incoming damage by military experience and caps it at current troop size.
Player-triggered battles at 17317 use a single initiative roll for up to
sixteen passes. Presentation delays and effects are left to the host.

17429 resolves allied victory. Captured forts spend two days in transition.
The original ecology handler enters this same code at 17443. 174B6 handles
an enemy victory, including a failure state if Paul is present. The
strategic state is exposed via `combat_refresh`, including the battle
balance at FDh. Late-story cinematics and the DOS battle interface are
outside the current test coverage.

The strategic map uses the separate query at 1627E. A contested site
or an occupied fort with allied fighters displays command text 76 and
one of the nine ONMAP gauges at sprite indices 142 through 150. At 160E9
the balance byte is rounded by adding 15 and shifting right five places.
The balance uses each side's proportion of surviving troops. The map
test compares the rendered panel against sprites 144, 146 and 148 and
verifies that viewing a remote fight preserves Paul's local battle byte.
Chief reports in PHRASE12 entries 364 through 367 describe individual
casualties using the counters at DS 0044 and 0046. The aggregate strength
losses from a massive attack are tracked separately at 0098 and 009A.

## Scouting

Job 5 at 172B0 first clears the concealed flag on the garrison and
reports its size. After a further delay it reports average strength.
Both delays shorten with military skill. A scout who stays too long
risks capture and a loss of charisma. The native test checks both
reports and capture at fort 01C4h.

## Verification

The test activates defenders at their original sites and selects the
village at 0218h and fort at 01C4h. It checks both outcomes. A comparison
with the corresponding 16-bit routines under Unicorn confirmed the target,
the two attached groups, the defense assignments and the enemy victory.
The comparison also identified the original slot byte retained when a
defeated group leaves the list. The native retirement path preserves it.

## Prisoners and liberation

After a successful defence, 1762A can retain one Harkonnen prisoner.
The low two bits of the event word must both be clear. The prisoner's
actor slot is 12, and his troop pointer is at 4768h. Command 156 uses
19584 to reduce resistance by 41 for each helper. A mask at EEh prevents
asking the same helper twice during one visit. Negative resistance enables
interrogation. The shared response phrases at narrator group 133 use
the helper's voice files.

1932E recalls a previously identified fortress or selects the nearest
hidden fort within 30 distance units. The prisoner's dialogue decides
when to disclose it. His action 8 removes the hidden bit on that site.

On taking a fort, 175EA reuses one enemy slot for an independent local
group. Moving this defender to the tail ends the linked-list traversal
at 16616. Remaining defenders go through the ordinary prisoner pass.
Two days later 16DBB moves the player and residents to the matching
sietch rooms, records the liberators and removes residual enemy units.
Command 151 shares the recruitment callback at 195C1 with 150. A rallied
group can be assigned work when the site is friendly. Weapons from the
captured fort remain in local inventory. The available count subtracts
weapons in use.

The native test exercises a two-helper interrogation, a real fort reveal,
conversion of the rooms at 01C4h, rallying a group and allocating its
first weapon. These scenarios use prepared troop records. A separate
Unicorn check matched all 4705 saved state bytes and 50681 world map
bytes after 17443, both with and without a prisoner. The room conversion
at 16DBB also matched all saved state bytes.
