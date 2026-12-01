# Playable combat

Local play supports two players with up to four enabled attacks per character. L, M, H, and S are logical slots. Each slot can have its own name, animation, frame data, contact box, and effects. The character's priority list orders simultaneous requests. Inputs buffer for six actionable ticks. A fighter can begin a move while grounded and outside stun, knockdown, wake-up, or an unfinished move.

The first attack tick is tick 0. Startup and recovery have no live attack boxes. During active ticks, a strike or throw uses either its authored rectangle or the matching Hit or Throw boxes on its animation frame. An attack connects once. Authored Hurt boxes take precedence over the default rectangles. Pushboxes constrain movement independently.

On each actionable tick, the simulation records input, advances fighters, resolves pushboxes, and collects both players' contacts before applying either. A grounded defender holding away from the contact can block while able to defend. High attacks require standing guard and low attacks require crouching guard. Mid attacks allow either. A block applies zero damage and half knockback. A hit deals damage and applies the configured reaction. Knockback moves the defender on subsequent actionable ticks and decays by one quarter per tick while in stun.

Ground throws bypass guard and armor. Simultaneous throws clash without damage. A throw takes priority over an opposing direct strike. A projectile spawns on its first active tick and sweeps horizontally between tick positions. It expires on contact, on its last lifetime tick, or after leaving the stage margin. At most eight projectiles can be live. For each player, a valid direct contact takes precedence over that player's oldest colliding projectile.

An invulnerability window prevents contact. An armor window consumes one armor charge on a non-throw hit and preserves the current attack when the defender survives. Hits during opposing startup can apply extra counter damage and hitstun. A launch sets upward speed. Knockdown has a configured grounded duration after landing, followed by the character's optional invulnerable wake-up ticks.

Super moves can spend meter on activation and earn a configurable amount on contact. Super freeze runs for the configured number of ticks starting at activation. Motion, projectiles, and the round clock pause, then the armed attack resumes on tick 0. Cinematic cues can be scheduled on activation or an unblocked hit that interrupts the target. They carry a name, actor and target IDs, and a stable sequence number. The queue holds up to 16 pending cues. New entries are skipped when full, and pending cues are discarded when a round ends. These cues provide timing and bindings for future cinematic playback.

A contact applies the longest hitstop from that tick. Hitstop captures new input edges while freezing movement, action ages, animations, and the round timer. Simultaneous hits trade, including simultaneous knockouts. On timeout, remaining health percentages determine the winner. Equal percentages produce a draw. A completed round holds the final state until restarted.

Stage coordinates determine spawn points, ground height, and movement boundaries. Camera limits and the background affect presentation. Studio and Runtime share the combat implementation and the SDL match view.
