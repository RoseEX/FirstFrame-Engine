# Playable combat

Phase 02 supports two local players with up to four enabled attacks per character. L, M, H, and S are logical slots. Each slot can have its own name, animation, frame data, hitbox, and effects. The character's priority list orders simultaneous requests. Inputs buffer for six actionable ticks. A fighter can begin a move while grounded and outside stun or another move.

The first attack tick is tick 0. Startup ticks have no live hitboxes. The next active ticks expose either the authored rectangle or the Hit boxes on the current animation frame. Recovery ticks cannot hit. An attack connects once. Authored Hurt boxes take precedence over the default standing or crouching rectangle. Pushboxes constrain movement independently.

On each actionable tick, the simulation records input, advances fighters, resolves pushboxes, and collects both players' contacts before applying either. A grounded defender holding away can block unless attacking or in hitstun. Blockstun absorbs the hit with zero damage and half knockback. A hit deals the authored damage and applies hitstun and full knockback. Knockback moves the defender on subsequent actionable ticks and decays by one quarter per tick while in stun.

A contact applies the longest hitstop from that tick. Hitstop captures new input edges while freezing movement, action ages, animations, and the round timer. Simultaneous hits trade, including simultaneous knockouts. On timeout, remaining health percentages determine the winner. Equal percentages produce a draw. A completed round holds the final state until restarted.

Stage coordinates determine spawn points, ground height, and movement boundaries. Camera limits and the background affect presentation. Studio and Runtime share the combat implementation and the SDL match view.
