# The effect system against the owner's guide

The owner's effects guide (2026-11-20, `art/reference/effects/effects_guide.webp`; an AI picture of theirs: its LIST and
its FEEL are the target, every word in it is the picture-maker's): "our effects are dull and one dimensional, we need a
much better effect system." Everything is drawn by `USOFxSubsystem` (`SOCombat`): pooled CPU particles on instanced
cards (glow, streak, star, smoke, and since 2026-11-21 the hexagonal cell), bullet-hole decals, short light flashes.
No Niagara: it runs headless and deterministic for the tests. First pass 2026-11-21. **Since 2026-11-28 the standard is
the owner's VFX rules (`docs/art/VFX_RULES.md`): the fourth pass and its state are the next section; the guide's
sections after it are as they stood before that pass, with what it changed noted.**

Status per bullet: DONE / PART / TO DO.

## The owner's VFX rules (2026-11-28): pass 4

"Upgrade all explosions, particle effects, weapon effects, abilities, environmental effects, and destruction effects":
the rules line by line. What changed underneath: a CLOUD is lit (`/Game/FX/M_SOFxCloud`: smoke, dust and mist take the
sun, the sky and the effect's own lights, and carry FIRE that burns down into its own smoke: `FSOFxParticle::Heat`); a
solid bit is solid (`M_SOFxChunk`, `ESOFxKind::Chunk`: debris, chips, clods, splinters, casings, cut out of their cards,
lit and lying flat where they come to rest); the air is bent (`M_SOFxHaze`, `ESOFxKind::Haze`: refraction); loose matter
comes in LAYERS (`USOFxSubsystem::Spawn` under an `FSOFxLayers` scope: three more with every loose particle, smaller
and quicker, bigger and slower, each its own time, turn and shade; `USOFxSubsystem::Density`, dev console
`SOFxDensity`); the pool holds 6,000 (1,500 before).

### Explosions
- Multiple staged events (flash, fireball, pressure wave, debris burst, secondary detonations, lingering smoke): DONE.
  `Blast(Fire)`: the flash (two lights on the air and a light on the world), the fireball (clouds born white-hot that
  roll out to the radius and burn down through yellow, orange and red into black smoke; jets of it; more of it a
  moment later), the pressure (one ring racing out along the ground, the air bent in a shell, everything hanging in
  the air thrown outward: `Push`), the debris (solid bits that land, bounce and lie; burning fragments dragging smoke;
  sparks; embers), two to five secondary detonations for a blast of 1.2 m and more (`Pop`), the smoke (boiling, a column
  that stands 4.5 to 8.5 s and leans on the wind, a low bank, dust at the rim), then the fire left burning. Nothing of
  it before the round lands. Test `ShatteredOrbit.Fx.ABlastIsStaged`.
- Large volumetric smoke clouds with realistic expansion: PART. Many lit, noise-shaped cards laid back to front, each
  round under the light, swelling fast and then slowly, eaten away from its rim as it ages. Not a true volume: no
  ray-marched smoke, no shadow of one puff on the next.
- Dynamic heat distortion round the centre: DONE (`HeatHaze`: three pools of bent air rising; the blast's shell).
  Seen only in motion: not yet judged by the owner in play.
- Shockwave ring affecting particles, foliage, cloth, debris: PART. Particles and debris: DONE (`Push`; a lump lying
  still is lifted again). Foliage: every plant in view lashes as in a hard gust and settles, by how near the blast is
  to the eye (`USOWeatherSubsystem::Shock` from `USOFxSubsystem::OnBlast`): not a ring passing through them one after
  another. Cloth: TO DO (there is no simulated cloth in the game yet).
- Burning fragments thrown outward with realistic trajectories: DONE (gravity, drag, a bounce, smoke left behind).
- Ground scorch marks and decals: PART. One soft dark mark, the size of the blast, fading after 25 s. No cracks, no
  soot streaks, nothing by the kind of ground.
- Dynamic lighting generated during detonation: DONE (the flash's light and the fire's own glow after it; they light
  the smoke from inside, because the smoke is lit).
- Scale explosion size dynamically according to damage and weapon type: DONE (everything is in units of the radius the
  weapon's data gives; how many of each thing by its root: a grenade's, a rocket's, a drum's, a wreck's).

### Particles
- Increase particle density by 300 %: DONE for loose matter (sparks, embers, drops, crumbs, puffs: three more with
  each; smoke two, thinner). One THING is still drawn once (a flash's core, a ring, a tracer, a bolt, a casing).
  Test `ShatteredOrbit.Fx.LooseMatterComesInLayers` (four impacts: three times the particles and more).
- Layered particles with different sizes, speeds, lifetimes; micro particles, dust, sparks, embers, smoke wisps,
  debris; colour variation; randomised rotation, scale, velocity, lifespan: DONE (the layers; sparks and embers cool
  from white-yellow to red as they age: `Cool`).
- No particle effect of a single emitter: PART. Blasts, impacts, flashes, plasma, abilities: DONE. Not rebuilt in this
  pass (they got layers only where they throw loose matter): the hit kinds on a body, the Sovereign signature, the
  reload effects, the loot beams' streaks, the rain.

### Weapon effects
- Larger muzzle flashes with multiple flash layers: DONE. A kinetic gun's flash is the blades, a white-hot set inside
  them, a ball of burning gas at the muzzle and a jet of it along the bore (seen from any side), its glare, its core,
  pale smoke, specks of powder, its light; a quarter to two fifths larger than it was.
- Heat haze around automatic weapons: DONE. A kinetic gun's barrel warms with each round (`ASOWeapon::BarrelHeat`: a
  rifle's is hot a second and a third into a burst) and the air over it shimmers while it fires, held to the gun; faint
  from its own eyes. Seen only in motion.
- Shell casings with physically simulated movement: PART. A brass tube, lit, thrown from the port found on the gun,
  tumbling, landing on the floor under it, bouncing, lying flat there 3 to 4.5 s. Not a rigid body: it knows only
  the floor under the port, not walls or what stands on the floor.
- Tracer rounds for high-calibre weapons: DONE (a heavy round's tracer is thicker and longer with a bead of fire at
  its head and the air it tore standing behind it a moment: `Tracer(..., Wake)`).
- Bullet impact variations by surface, sparks for metal, dust for dirt and sand: DONE before; the bits thrown off are
  solid now, the sparks short and cooling.
- Energy particles for plasma weapons, ionized trails: DONE (the glowing air behind a bolt; motes shed along its way).
- Lingering smoke after sustained firing: DONE (`BarrelSmoke`: wisps leaving the muzzle one after another for a second
  or two after the trigger is let go, each from where the muzzle is by then, then the wind's).
  Test `ShatteredOrbit.Fx.AHotBarrelShimmersAndSmokes`.

### Energy weapons
- Dynamic energy trails: DONE before. Electrical arcs: DONE (`Arcs`: off the muzzle, along the surface where a bolt
  lands, at each secondary event). Plasma distortion: DONE (`Shimmer` at the muzzle and where it lands). Particle
  discharge: DONE. Secondary particle events on impact: DONE (one to three crackles near the place a tenth to a third
  of a second after: a pop of light, arcs, a spit of motes).
- Animated emissive materials: PART. Every gun's own lights breathe and flare as a round leaves
  (`USOGunRigComponent::SetGlowLevel`): their STRENGTH moves. Nothing moves IN them (no light running along a
  conduit, no pattern): that is material work on the guns themselves.

### Environmental effects
- Wind affects smoke, dust, fog, debris: PART. Smoke, dust, haze, embers and light debris (torn grass) lean on the
  weather's wind, at a fifth of its speed (`ASOPlayerController::PlayerTick` hands it to the effects). The engine's
  fog does not move; heavy debris does not.
- Debris remains active after explosions: DONE (it lies 3.5 to 8 s and a later shock lifts it). It is gone after that.
- Sand, snow, leaves, vegetation react to impacts: PART. A blast on grass, dirt, water or steel throws that ground's
  own matter up (blades, clods, drops, sparks); plants lash (above). No snow in the game; no plant bends at the place
  it was hit.
- Weather particles interact with world lighting: PART. The city's steam and smoke are lit clouds now. Rain streaks,
  splashes and sheets are still drawn unlit.
- Atmospheric particles in large environments: PART. Motes of dust drifting round the eye on the wind (more in a dry
  wind, none in rain), unlit. Nothing far off.

### Ability effects
- Multiple layered systems: DONE. Visible charging phase: DONE for every ability with a wind-up of 0.12 s and more,
  a player's and a creature's (`Charge` from `ASOCombatCharacter::OnAbilityWindUp`: motes of its light streaming in
  to its user, a core that grows, dust drawn in, the air tight round it, its light). Impact phase: DONE before (the
  ring along the ground is one front now). Lingering aftermath: DONE for the slam, the pulse, the strike and the
  brace (`Aftermath`); a thrown charge's is its fire and smoke.
- Secondary environmental interaction: PART. Dust drawn in and raised, what hangs in the air thrown outward, debris
  lifted. No mark left on the ground, nothing by the kind of ground.
- The creatures' ranged moves (the void bolt, the marksman's shot, the barrage, the eruption, the rally) got the
  charge only: their impacts are as they were.

### Lighting
- Temporary dynamic lights for every major effect, colour matched, proper fade: DONE (a pool of eight point lights,
  each fading by its own curve; with more than eight at once the oldest is taken).
- Volumetric lighting support where appropriate: PART. The lights scatter in volumetric fog where a level has it, and
  lit clouds take them. No light shafts through smoke.

### Quality standard
- Impressive from first person, third person and long distances: PART. Judged in stills from the eyes and from a free
  camera at 6 to 12 m. Not judged beyond 50 m; nothing changes with distance (no levels of detail).
- Readability first: no warning on the ground was changed. A larger flash on the sights was not judged in play.

### What this pass cost
Measured at the busiest moment of `SOCaptureSeries 1 43` (a shotgun pumped into ten creatures with a bottle and a drum
going off among them), at 1920 x 1080 on this machine (an RTX 4070 Ti): the pool peaked at 3,187 of its 6,000 with none given way; the effects' game-thread work was 1.25 ms at its worst (0.38 before this pass); frames held 9-11 ms (8.3-9.7 before), the graphics card's own time 9.3-10.6 ms. A mid-range card was not measured.

### Fixed after the owner's first look (2026-11-29: "the explosion and smoke from guns are too slow as in it's like in 10-20 fps so it's slow and stuttering")
Every card's shape came from the engine's per-instance random, which belongs to the card's place in the draw list, not to the particle; the list is sorted back to front every frame and a particle that dies is swapped out, so puffs, flames and chips took each other's shapes several times a second: a flipbook. Each particle now carries its own seed from birth (`FSOFxParticle::Seed`, the ninth number a card carries; `import_assets._fx_stable_seed`).

### Seen in a dark place (L_Meridian's storm)
A blast's flash whites out the whole picture there: the eye's exposure is opened far up for the dark and the effects' light is made for daylight. OPEN: the effects' brightness should follow the exposure.

### Not done, not checked
- Nothing was judged in MOTION by the owner: stills and slowed stills only.
- A mid-range card was not measured.
- The Sarketh's slugs, the hit kinds, the Sovereign signature and the reload effects were not rebuilt.
- No new sounds (a secondary detonation, a charge gathering and a hot barrel are silent).

## Weapon fire

## Weapon fire
- Assault rifle sharp and punchy, SMG fast and small, battle rifle controlled, sniper loud and long, shotgun massive
  and wide: DONE. `USOFxSubsystem::EFlash` (Rifle / Short / Long / Shotgun / Heavy / Launcher), picked from the
  archetype's name in `ASOWeapon` (`shotgun`, `sniper` / `scout` / `bolt`, `smg` / `sidearm` / `handcannon`,
  `hmg` / `lmg`, `rocket` / `launcher`): the blades' length and width, the core, the smoke, the light, burning
  powder thrown out, and a ring of pressure across the bore for the long guns, the shotguns and the launchers.
- Energy bright and otherworldly: DONE before (`PlasmaFlash`); the Sarketh's rail flash (`SlugFlash`).
- Exotic unique: DONE (pass 3, 2026-11-22). Our top rarity is Sovereign (its id is still `exotic`): a Sovereign copy
  signs every shot in gold on top of its gun's own effects (`ASOWeapon::IsSovereign`, `USOFxSubsystem::SovereignFlash`:
  a crown of gold motes opening round the bore, a halo, two blades of light).
- Shell ejection (ballistic): DONE. `Casing`: a brass bar and its glint out of the ejection port found on each gun's
  own bounds (ahead of the grip, right flank, high), carried with the shooter, landing on the floor under it and
  skittering to rest (`FSOFxParticle::FloorZ` / `Bounce`).
- Lights up the environment, sparks and smoke: DONE (light per flash, smoke per kind, sparks for the heavy kinds).

## Impact effects
- Bullet impact on metal (sparks and metal debris), concrete (dust and fragments): DONE. `ESurface` read from the hit's
  own names (`SurfaceOf`: physical material, material, component, actor; the floor's footsteps read the same rule),
  each with its own look and sound: metal (sparks, ricochets, a hot point, `impact_metal`), concrete (sparks off the
  aggregate, dust, chips, `impact_hard`), dirt and grass (a clod, crumbs, torn grass, `impact_dirt`), wood
  (splinters, `impact_wood`), water (drops, a ring, mist, `impact_water`). Bullet holes on concrete, metal, wood.
- Flesh (blood and hit reaction): DONE before (blood mist and drops; the body's flinch in `ASOEnemy::HitReact`).
- Energy impact: DONE before (`PlasmaImpact`).
- Critical hit (larger), shield hit (shield break effect), weak point (distinct): DONE. `HitKind` on the shooter's
  own machine from the hit's confirmation (`FSOHitReport`, now with `bShieldBroken`): a shield hit lights a lattice
  of hexagonal cells round the point (`shield_hit`); a shield broken throws the cells off the body with a flash
  (`shield_break`); a critical flares larger with lines out; a weak point bursts in gold with a ring opening on
  the surface.

## Explosions and destruction
- Grenade (powerful area damage), rocket (large and cinematic): DONE (pass 2, 2026-11-21). `Blast(Fire)`: a white-hot
  flash the size of the blast, the fireball rolling up and out to its radius with torn tongues, black smoke boiling
  after it, a ring of dust racing out along the ground, debris and embers thrown to the edge and landing, a column of
  smoke standing for seconds, the ground scorched, the shock along it, and fire left burning; nothing of it before
  the round lands. A blast that lands knocks the local player's view and pulses fire at the screen's edge
  (`OnBlast` -> `ASOCharacter::OnBlastNearby`).
- Energy explosion (sci-fi): DONE. `Blast(Zap)`: arcs of light stepping out in jagged chains, a ring on the surface.
- Environmental explosion (reactive environment), vehicle explosion: DONE (pass 3). `ASOExplosive` (SOCombat): a fuel
  drum, a gas bottle, a Sarketh crystal cell (their power: an amber burst) and a wrecked car, our own models
  (`tools/blender/explosives.py`, paint `explosive_maps.py`, through the gate; `SO_IMPORT_ONLY=explosives`,
  `/Game/Props/Explosives`) with sounds of their own (`sfx_synth.py ... explosives`). Rounds, blows and blasts hurt one
  as they hurt a body (`USOCombatStatics::ApplyDamage`, `USOProjectileSubsystem::ApplySplash`); holed past half it is
  lit (a jet of flame out of the hole, its light, smoke, a hiss) and goes by itself a moment later; at nothing it goes
  at once; a blast sets the next one off a beat later (a row ripples); its splash is the shooter's (what it kills is
  theirs). A wreck takes the most, is thrown up by its own blast, comes down askew with a shock of dust and burns
  black for twenty seconds. Meridian Fall puts 47 down by its fights from its plan (`"explosives"`: clusters near spawn
  groups, `ASOOperation::SpawnExplosives` finds each a level place on the ground clear of every spawn point); the
  range has ten (`make_test_map.py`).

## Ability effects
- Ours are the strike's sweep, the slam's and the charge's shockwave, the brace's ward, the warnings on the ground
  (DONE before). The guide's void / arc / solar / stasis / healing are other games' abilities: ours take their own
  look as each ability is designed.

## Projectiles and tracers
- Ballistic tracer, energy bolt, plasma, rocket trail: DONE before (`Tracer`, `PlasmaBolt`, `SlugRound`, `Trail`).
- Exotic projectile: DONE (pass 3). A Sovereign round's way is marked as it passes: a helix of gold motes wound round
  the line (a turn every 36 cm) and an orb riding its head (`SovereignTrail`); where it lands a sigil of six gold cells
  opens on the surface with motes rising (`SovereignMark`).

## Environmental
- Dust and debris (reactive to explosions): DONE (debris, dust, the column).
- Smoke lingering: DONE (the column lives 2.5-4 s; impacts leave dust).
- Fire spreads and persists: DONE (pass 2). `Burn`: licks of flame (streak cards standing up, short-lived and many,
  orange going red, a glow at each root, a bed of embers), embers rising and falling, smoke, over a patch for its
  time (a grenade 2.2 s, a rocket 4.5 s), thicker toward the middle, dying down in its last third; lit only when
  the blast lands.
- Sparks (metal and electrical): DONE (metal impacts, the zap's arcs).
- Weather: DONE (pass 3). Beside the rain streaks round the eye (`USOWeatherSubsystem`): where the rain lands, a crown
  of beads opening on the ground and two drops thrown up, ~340 a second near the eye at full rain (the top surface
  found a metre a cell over 40 x 40 m, a few traces a frame), none under a roof; a storm's sheets of rain, tall faint
  veils drifting across the distance on the wind. Meridian's storm shows all of it.

## Loot and pickup
- Beams per rarity, glow and pulse, visible from a distance: DONE before (the HUD's beams and the world's streaks).

## UI feedback
- Shield break, low health, ability ready, level up, mission complete: DONE before (the HUD's edge effects and
  banners; level up and the loop's beats 2026-11-21).

## Pictures and tests
`SOCaptureSeries 1 41` (files `SO_fx_01_impacts`, `01b_impacts_later`, `02_flashes`, `03_casings`,
`03b_casings_third`, `04_hit_kinds`, `05_grenade`, `06_rocket`, `06b_rocket_later`, `07_fire_after`, `08_energy_burst`).
Tests `ShatteredOrbit.Fx.SurfaceOfAHit`, `ImpactsPerSurfaceAndHitKinds`, `CasingsLandOnTheFloor`.
Budget (before pass 4): the pool held 1500 particles; a rocket's blast spent about 60, a burn about 20 a second, a
metal impact 30. Since pass 4 the pool holds 6,000 and a rocket's blast spends about 600.
Pass 4's pictures: the same set, and `fx_09_barrel_hot`, `10_barrel_smoke`, `10b`, `11_barrel_smoke_third`,
`12_plasma_lands`, `12b_plasma_secondary`, `13_charge`, `13b_impact`, `13c_aftermath`. Its tests:
`ShatteredOrbit.Fx.ABlastIsStaged`, `LooseMatterComesInLayers`, `ShockAndWindMoveWhatHangs`, `AHotBarrelShimmersAndSmokes`.

## The cost (pass 3)
Measured with `SOFxStats` (dev console: particles alive, the most at once, the last and the worst frame's work on the
game thread, how many gave way for the cap) in `SOCaptureSeries 1 43` at 1920 x 1080 on this machine: a row of drums,
a wreck and a cell going off, then the busiest moment (a shotgun pumped into ten creatures' shields with a bottle and
a drum going off among them). The pool peaked at 1,492 of its 1,500; the effects' game-thread work was 0.38 ms at its
worst and 0.21 ms in the busiest moment; frames held 8.3-9.7 ms. A full pool used to drop its oldest particle by
taking the first of the array out (every other one moved, 1,500 at a time, for each new one): now one of the furthest
through its life, of eight slots from a walking cursor, gives way (O(1)). Not measured: the GPU's share on a mid-range
card.

## Still to do (the owner's guide)
Ability effects (void, arc, solar, stasis, healing) take their own look as each ability is designed. What the VFX
rules still ask is in "The owner's VFX rules" above (every PART and TO DO).
