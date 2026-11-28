# VFX rules (the owner, 2026-11-28)

The owner's rules for every explosion, particle effect, weapon effect, ability, environmental effect and destruction
effect in the game, posted on 2026-11-28 as the first of three related rules ("i am going to give you three new rules
in three posts that are some what related so commit them to memory and start working on them"). Word for word below.
The games it names are a QUALITY TARGET only: nothing of their names, looks or effects is used (the hard rule: no
names, terms or text from other games).

What of it exists, what is missing and what was measured is `docs/orion/reports/EFFECTS.md`: keep it honest.

---

VFX OVERHAUL RULES - TRIPLE-A QUALITY

Upgrade all explosions, particle effects, weapon effects, abilities, environmental effects, and destruction effects to modern AAA looter-shooter quality comparable to Destiny 2, Halo Infinite, and Unreal Engine 5 showcase projects.

EXPLOSIONS:
- Multiple staged explosion events instead of a single burst.
- Initial flash, fireball, pressure wave, debris burst, secondary detonations, lingering smoke.
- Large volumetric smoke clouds with realistic expansion.
- Dynamic heat distortion around explosion center.
- Shockwave ring affecting particles, foliage, cloth, and debris.
- Burning fragments thrown outward with realistic trajectories.
- Ground scorch marks and impact decals.
- Dynamic lighting generated during detonation.
- Explosion size scales based on damage and explosive yield.

PARTICLES:
- Increase particle density by 300%.
- Use layered particles with different sizes, speeds, and lifetimes.
- Add micro particles, dust, sparks, embers, smoke wisps, and debris fragments.
- No particle effect should consist of a single emitter.
- Combine multiple emitters into a unified effect stack.
- Add color variation within realistic ranges.
- Add randomized rotation, scale, velocity, and lifespan.

WEAPON EFFECTS:
- Larger muzzle flashes with multiple flash layers.
- Heat haze around automatic weapons.
- Ejected shell casings with physics.
- Tracer rounds for high-caliber weapons.
- Impact particles based on surface type.
- Metal impacts generate sparks.
- Dirt impacts generate dust.
- Energy weapons generate plasma particles and ionized trails.
- Lingering smoke after sustained firing.

ENERGY WEAPONS:
- Dynamic energy trails.
- Electrical arcs.
- Plasma distortion effects.
- Particle discharge effects.
- Animated emissive materials.
- Energy impacts produce secondary particle events.

ENVIRONMENTAL EFFECTS:
- Wind affects smoke, dust, fog, and debris.
- Debris remains active after explosions.
- Sand, snow, leaves, and vegetation react to nearby impacts.
- Dynamic weather particles interact with world lighting.
- Atmospheric particles visible in large environments.

ABILITY EFFECTS:
- Every major ability uses multiple layered particle systems.
- Visible charging phase.
- Impact phase.
- Lingering aftermath phase.
- Secondary environmental interaction effects.

LIGHTING:
- Every major effect generates temporary dynamic lights.
- Color matched to effect source.
- Proper light fade timing.
- Volumetric lighting support.

QUALITY STANDARD:
- Effects should remain visually impressive from first-person, third-person, and long distance views.
- No effect should appear flat, empty, or use a single sprite.
- Prioritize readability while maximizing spectacle.
- All combat encounters should feel powerful, cinematic, and visually rewarding.
