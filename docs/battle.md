# Battle display

At 12DD3 the game branches on DS:002B. For a contested location it loads
the layout, invokes 10ACD and draws the normal lower panel over the
battlefield. Callback 10B45 runs every three DOS timer ticks (15 ms). The
animation can continue between orders. DOS releases the loop of sound 3
when stopping this animation at 10B21.

The background uses ATTACK.HSQ sprites 2 and 3 tiled across the rectangles
at DS:1582 and 158A. The list at DS:11DD supplies the silhouette at row 76
and the foreground at row 134. Location refresh at 1503C chooses sprite 47
for a sietch, 48 for the palace and village group and 51 for a fortress.

10C3B launches bursts from the four signed coordinate pairs at DS:1592.
Sprites 4 through 19 use the velocity pairs at DS:15A2. Sprites 20 through
27 use bearings and fractional motion. 10B86 scatters explosions between
rows 48 and 95 with frames through 45. 10D0D changes 28 palette registers
from entry 128, using sprite slots 53 through 55 as RGB tables. The native
renderer redraws moving objects over a cached background, preserving the
clock at row 137. During the intro all 152 rows are available. On countdown
16 or 10 DNVGA:08E2 installs the full flash. Between peaks DNVGA:09D7
divides the signed difference from the target by the remaining step count.
The renderer stores these intermediate values in six-bit DAC units.

1C58A removes a projectile immediately by shifting later records. 10C35
still advances the loop index and uses the original iteration count. The
shifted record waits for the next tick while the old tail can still
consume bits from the rotating word. Both details affect later launches.

17317 resolves a directed battle before its twenty palette events. The
combat code owns the sixteen selection passes and all casualty changes.
The remaining strengths at DS:94 and 96, their losses at 98 and 9A and the
balance at FD feed private animation seeds. There is no numeric overlay in
the original attack callback. The visual random streams use the DOS
multipliers independently of campaign randomness. Projectile choices can
differ from DOS, which interleaved display callbacks and simulation.
The twenty directed flashes are replayed exactly from the copied masked
random state at the end of combat_battle. The low bit selects countdown
11 or 17, and the high byte selects a delay of 40 or 42 ticks.

The test runs the same fight twice with and without rendering. It compares
the complete data segment and both following random draws, checks the
untouched panel and exercises all six silhouette variants.

## Comparing the intro attack to the executable

With Python 3 and Unicorn 2 installed, run
`python tools/check_attack.py build/Release/battle_test.exe` from the
source root. The test binary reads and decompresses ATTACK and DNVGA
from the supplied archive. The script checks the executable digest, runs
10ADF through 10AFB to draw the background, then calls 10B45 and draws
each active sprite through 1C30D. It compares all 48,640 indexed scene
pixels and 84 changing DAC bytes for 400 frames per seed/rotation pair.
The four seeds are 42, 0, 9377 and 1. Each is tested with rotation words
0 and 33159. All 3,200 frames matched.

The comparison isolates the callback. Both sides receive the same initial
state and redraw the moving sprites over a cached backdrop. Sheet loading,
dirty rectangles, physical presentation, sound and timer scheduling are
outside the comparison. These results do not establish identical seeds at
the start of a full playthrough.
