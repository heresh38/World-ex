#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "SOFxSubsystem.generated.h"

class UDecalComponent;
class UMaterialInstanceDynamic;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMesh;

/** Particle look: which instanced card set draws it. */
enum class ESOFxKind : uint8
{
	Glow,   // additive soft dot (embers, sparks seen head-on)
	Streak, // additive card stretched along the velocity (tracers, spark streaks)
	Star,   // additive muzzle-flash star, along a direction
	Smoke,  // a CLOUD, lit by the world and by the effect's own lights: smoke, dust, mist, and fire that burns down into its smoke (Heat)
	Cell,   // a hexagonal cell of light (a shield's skin), lying on the surface it was hit on
	Haze,   // the air bent by heat or by pressure: nothing of its own is drawn, what lies behind it shimmers
	Chunk,  // a solid bit, lit and shadowed as the world is: a shard of debris, a chip, a clod, a splinter, a spent casing
	Count
};

class ASOWeapon;

/** A particle's hold on a gun: a point in the gun's rig frame it keeps its place against. Each frame the particle is
 *  moved by however far that point moved, so what a gun breathes out, draws in or spits stays WITH the gun through a
 *  turn, a stop or the viewmodel's sway (spawned with the holder's velocity of the moment, a reload's cloud hung in the
 *  air where the reload began: the owner, 2026-11-20). Its own velocity is on top of that. */
struct FSOFxAnchor
{
	TWeakObjectPtr<const ASOWeapon> Gun;
	FVector Local = FVector::ZeroVector;  // the point, in the gun's rig frame
	FVector Last = FVector::ZeroVector;   // where it was last frame (world)
	bool IsSet() const { return Gun.IsValid(); }
};

struct FSOFxParticle
{
	ESOFxKind Kind = ESOFxKind::Glow;
	FSOFxAnchor Anchor;
	FVector Position = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	FVector Axis = FVector::ForwardVector; // Star / fixed streak direction
	float Gravity = 0.0f;                  // cm/s^2 down
	float Drag = 0.0f;                     // 1/s
	float Age = 0.0f;
	float Life = 1.0f;
	float Delay = 0.0f;                    // seconds before it appears
	float Size0 = 10.0f, Size1 = 10.0f;   // cm
	float Length = 0.0f;                   // Streak / Star length (cm); 0 = from speed
	float Intensity0 = 1.0f, Intensity1 = 0.0f;
	FLinearColor Color = FLinearColor::White;
	float Spin = 0.0f;
	bool bFlat = false;  // lies on the surface whose normal is Axis (pools) instead of facing the eye
	bool bHold = false;  // Intensity0 held over the life with a short fade in / out (instead of Intensity0 -> 1)
	bool bWhole = false; // a streak drawn at its whole Length from the start (it lies where it is, it does not grow out of a muzzle)
	float FloorZ = -1.0e9f; // a floor it lands on (casings, debris): below it, it bounces and comes to rest
	float Bounce = 0.0f;    // how much of its fall it keeps on landing (0: no floor, it falls through)
	float Wind = -1.0f;     // how hard the wind takes it, 1/s (-1: as its kind does: smoke and haze drift, a spark does not)
	float Trail = 0.0f;     // smoke it leaves behind it as it flies, puffs a second (a burning fragment)
	float TrailDue = 0.0f;
	bool bSolo = false;     // one thing, drawn once: never given its layers (USOFxSubsystem::Spawn)
	bool bFreeAtBirth = false; // held to its gun only until it appears (smoke that leaves a muzzle and drifts)
	float Glow = 0.0f;      // its own light in its own colour: a vapour that shines, a fragment still hot (0: it only takes the world's light)
	float Heat = 0.0f;      // a cloud: the FIRE in it as it is born (1: white-hot at its heart); it burns down over HeatShare of its life and what is left is its smoke
	float HeatShare = 0.45f;
	float Cool = 0.0f;      // a spark, an ember: cooling as it ages, white-yellow to orange to red (1: all the way)
	float Streak = 1.0f;    // scale on a streak's own length from its speed (a micro spark's is short)
	float SpinRate = 0.0f;  // degrees a second it turns (a chip tumbling through the air)
	float Tall = 1.0f;      // a card's height to its width (a flame stands taller than it is wide, a splinter is long)
	float Metal = 0.0f;     // a chunk: bare metal (brass, steel) that glints, not a lump that only takes light
	uint8 Shape = 0;        // a chunk: 0 a shard, 1 a casing
	float Seed = -1.0f;     // its own shape, kept for its life (given as it is added: -1 = not yet)
};

/**
 * Combat effects without Niagara (authorable headless, deterministic for tests): a pooled CPU particle system drawing
 * the Blender effect cards through instanced meshes (one draw per look), bullet-hole decals (ring buffer), and short
 * point-light flashes. All presentation: nothing here affects gameplay. Runs on every machine that renders.
 */
UCLASS()
class SOCOMBAT_API USOFxSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** What a round hit, read from the hit's own names (the physical material, the material, the component, the
	 *  actor; the floor's footsteps read the same): the impact takes its look and its sound from it (the owner's
	 *  guide, 2026-11-20: "bullet impact (metal): sparks and metal debris; (concrete): dust and fragments"). */
	enum class ESurface : uint8 { Concrete, Metal, Dirt, Grass, Wood, Water };
	static ESurface SurfaceOf(const FHitResult& Hit);
	static FName SurfaceName(ESurface Surface);

	/** How a muzzle flash is shaped, by the kind of gun (the guide: "assault rifle: sharp and punchy; SMG: fast and
	 *  aggressive; battle rifle: controlled and powerful; sniper: loud and impactful; shotgun: massive close-range
	 *  impact"). The light guns' plasma bloom and the Sarketh's rail flash are their own (PlasmaFlash, SlugFlash). */
	enum class EFlash : uint8 { Rifle, Short, Long, Shotgun, Heavy, Launcher };

	/** Muzzle flash along Dir (star + light + a wisp of smoke). */
	/** The flash at the muzzle: tongues of flame in the gun's own colour, a hot core, a wisp of smoke. bThroughScope:
	 * the shooter is looking down a magnified optic (a flash at arm's length fills the lens: only a flicker is drawn). */
	void MuzzleFlash(const FVector& Muzzle, const FVector& Dir, float Scale = 1.0f, bool bOwnEyes = false,
		const FLinearColor& Color = FLinearColor(1.0f, 0.74f, 0.4f), bool bThroughScope = false, EFlash Style = EFlash::Rifle);

	// --- Plasma: what a light gun fires. Not a bullet: a bolt you can see fly. -------------------------------------
	/** A bolt of plasma from the muzzle to where it lands, at its own speed (cm/s): a white-hot core in a corona of
	 *  the gun's colour at the FRONT of a short tail (longer the faster it flies), and what it leaves behind it: the
	 *  air along its path glows as it passes, a length at a time, and cools within a tenth of a second.
	 *  Size: 1 = a rifle's bolt. */
	void PlasmaBolt(const FVector& From, const FVector& To, float Speed, const FLinearColor& Color, float Size = 1.0f,
		const FVector& Carry = FVector::ZeroVector);

	// --- A light gun's reload (and its heat): what it looks like as the gun works. All of it carries the holder's
	// velocity (Carry), so it stays with the gun; bOwnEyes = seen by its own player from the body's eyes (smaller, the light kept off the hands). ---
	/** The heat purged out of an open flap At, along Out, for Duration seconds: a jet of glowing gas that blooms and
	 *  rises, a white-hot core at the opening, sparks thrown out, its light on the hands. Strength 1 = a reload's
	 *  purge; a little after a long burst (the gun venting its heat by itself). */
	void ReloadVent(const FVector& At, const FVector& Out, const FLinearColor& Color, float Duration, float Strength, const FVector& Carry, bool bOwnEyes,
		const FSOFxAnchor& Anchor = FSOFxAnchor());
	/** Energy drawn in from the air through an open flap At (Out = the way it faces) for Duration seconds: motes of
	 *  light appearing all round and streaming in, a glow at the opening that grows as it fills. */
	void ReloadIntake(const FVector& At, const FVector& Out, const FLinearColor& Color, float Duration, const FVector& Carry, bool bOwnEyes,
		const FSOFxAnchor& Anchor = FSOFxAnchor());
	/** A battery's lock releasing: a puff of vapour and a spit of light round its seat. */
	void ReloadCellPop(const FVector& At, const FLinearColor& Color, const FVector& Carry, bool bOwnEyes, const FSOFxAnchor& Anchor = FSOFxAnchor());
	/** The gun charging up as it closes: a ring of its light swelling round it and a flash. */
	void ReloadCharge(const FVector& At, const FLinearColor& Color, float Duration, const FVector& Carry, bool bOwnEyes, const FSOFxAnchor& Anchor = FSOFxAnchor());

	/** Plasma landing: it splashes: a flare, drops of it thrown out ALONG the surface, a breath of vapour, a glow on
	 *  the place that cools over half a second, and light by its size (a pellet's is small: a shotgun's pattern must
	 *  not flood a wall). No bullet hole, no dust: nothing solid struck. bFlesh: smaller; the blood is Impact's. */
	void PlasmaImpact(const FVector& Point, const FVector& Normal, const FLinearColor& Color, float Size = 1.0f, float Delay = 0.0f, bool bFlesh = false);

	/** The muzzle of a light gun as it fires: a bloom of its light and a few motes thrown forward. No flame, no smoke. */
	void PlasmaFlash(const FVector& Muzzle, const FVector& Dir, float Scale, bool bOwnEyes, const FLinearColor& Color, bool bThroughScope = false);
	int32 GetPlasmaBolts() const { return PlasmaBolts; }

	// --- The Sarketh's slugs (docs/orion/SARKETH_WEAPONS.md): a crystalline slug in an amber field ----------------
	/** A slug from From to To at Speed (cm/s): a white-hot core in an amber shell at the front of a SHORT golden-orange
	 *  trail, drawn in the shooter's frame (Carry) as a plasma bolt is. Size: 1 = the rifle's slug; Bright: 1, more as
	 *  the gun's crystal heats. Delay: seconds before it appears (a slug going on out of a body). */
	void SlugRound(const FVector& From, const FVector& To, float Speed, float Size = 1.0f, float Bright = 1.0f, const FVector& Carry = FVector::ZeroVector,
		float Delay = 0.0f);
	/** Its shell rupturing where it lands: a sharp orange flash, white and gold sparks, dark smoke and a glowing mark
	 *  (into a body: the flash and sparks only). Splash > 0 (a Breach Charge): the whole burst, that radius (cm). */
	void SlugImpact(const FVector& Point, const FVector& Normal, float Size = 1.0f, float Delay = 0.0f, bool bFlesh = false, float Splash = 0.0f);
	/** The muzzle: a hard white-gold flash and the amber field tearing off the slug; no flame, no smoke. */
	void SlugFlash(const FVector& Muzzle, const FVector& Dir, float Scale, bool bOwnEyes, float Bright = 1.0f, bool bThroughScope = false);
	int32 GetSlugs() const { return Slugs; }
	/** (where and when plasma last lit what it struck: a pattern of pellets lights the place once) */
	FVector LastPlasmaLightAt = FVector::ZeroVector;
	double LastPlasmaLightTime = -1.0;

	/** A tracer from the muzzle to where the round lands, at the round's speed (cm/s). */
	void Tracer(const FVector& From, const FVector& To, float Speed, const FLinearColor& Color = FLinearColor(1.0f, 0.74f, 0.4f), float Width = 2.2f,
		float Length = 380.0f, bool bBolt = false, float Wake = 0.0f);

	/** What a slow projectile looks like in flight and where it lands. */
	enum class ETrail : uint8 { Rocket, Acid, Bile, Brood };

	/** A slow projectile (rocket, horror goo): a glowing head that flies the real ballistic arc for FlightTime,
	 *  leaving smoke (rocket) or drips (goo) behind it. */
	void Trail(const FVector& From, const FVector& Velocity, float Gravity, float FlightTime, ETrail Kind, const FLinearColor& Color);

	/** What a blast looks like. */
	enum class EBlast : uint8 { Fire, Acid, Zap };

	/** An explosion / splash / energy burst of about Radius cm, Delay seconds from now. */
	void Blast(const FVector& Point, const FVector& Normal, float Radius, EBlast Kind, const FLinearColor& Color, float Delay = 0.0f);

	/** A blow into the ground: a ring of light racing out along it to Radius, dust lifting behind the ring, chips
	 *  thrown up from the middle. */
	void Shockwave(const FVector& Point, float Radius, const FLinearColor& Color, float Delay = 0.0f);

	/** A blow through the air: an arc of light fanned across HalfAngle (degrees) in front of Origin, out to Reach. */
	void Sweep(const FVector& Origin, const FVector& Forward, float Reach, float HalfAngle, const FLinearColor& Color);

	/** A warning on the ground: where an area attack lands, Time seconds from now. A ring (HalfAngle 180) or a sector
	 *  (opening along Yaw, HalfAngle degrees to each side) of Radius cm, drawn on whatever lies under it, filling
	 *  from the middle outward: when the fill reaches the rim, it lands. Follow: it stays under that actor's feet and
	 *  turns with it (a blow whose user still turns with its target). */
	void Warn(const FVector& Point, float Radius, float HalfAngle, float Yaw, float Time, const FLinearColor& Color, const AActor* Follow = nullptr);

	/** A line of sight made visible: a thin line of light from Shooter (Offset in its own frame) to Target for Time
	 *  seconds. It follows the target until the last Lock seconds, then holds still where it was: what comes down it
	 *  misses whoever moved after that. It thickens and brightens as the time runs out. */
	void AimLine(const AActor* Shooter, const FVector& Offset, const AActor* Target, float Time, float Lock, const FLinearColor& Color);
	int32 GetNumAimLines() const { return AimLines.Num(); }

	/** Warnings on the ground right now. */
	int32 GetNumWarnings() const { return Warnings.Num(); }

	/** A field coming up round a body standing at Feet: lines of light rising in a ring to about Height. */
	void Ward(const FVector& Feet, float Height, const FLinearColor& Color);

	/** A round hitting something: on a creature a mist of Blood; on the world what the SURFACE gives (metal: sparks
	 *  and ricochets; concrete: dust and chips; dirt and grass: a clod thrown up; wood: splinters; water: a splash)
	 *  and a bullet hole where one stays. Delay = flight time. */
	void Impact(const FVector& Point, const FVector& Normal, bool bFlesh, const FLinearColor& Blood, float Delay = 0.0f, bool bDecal = true,
		ESurface Surface = ESurface::Concrete);

	/** A spent casing thrown from the ejection port (Port, world) out to the gun's right (Out) and up (Up), tumbling,
	 *  carried with the shooter, landing and bouncing on FloorZ (the guide: "shell ejection (ballistic)"). Size
	 *  scales a rifle's. */
	void Casing(const FVector& Port, const FVector& Out, const FVector& Up, const FVector& Carry, float Size, float FloorZ);

	/** What a hit on a BODY shows beyond its blood (the guide: "shield hit: shield break effect; critical hit: larger
	 *  hit effect; weak point hit: distinct visual feedback"): at Point, the surface facing Normal. A shield hit
	 *  lights the shield's cells round the point; a shield broken throws them off; a critical flares larger; a weak
	 *  point bursts in its own colour with a ring. */
	void HitKind(const FVector& Point, const FVector& Normal, bool bShield, bool bShieldBroken, bool bCrit, bool bWeak, const FLinearColor& Color);

	// --- Sovereign: the top rarity's own signature (the owner's guide: "exotic weapon: unique and memorable; exotic
	// projectile: unique and distinctive"; our top rarity is Sovereign). Gold, on top of the gun's own effects. ------
	/** A crown of gold opening round the bore as it fires, a halo, two blades of light forward. */
	void SovereignFlash(const FVector& Muzzle, const FVector& Dir, float Scale, bool bOwnEyes, bool bThroughScope);
	/** Its round's way marked as it passes: a helix of gold motes wound round the line, appearing as the round goes
	 *  by, and an orb of gold riding the round's head. Carry: the shooter's velocity (the line is drawn in its frame). */
	void SovereignTrail(const FVector& From, const FVector& To, float Speed, const FVector& Carry = FVector::ZeroVector);
	/** Where it lands: a ring of six gold cells opening on the surface (a sigil), motes rising off it, a flash. */
	void SovereignMark(const FVector& Point, const FVector& Normal, float Delay = 0.0f);
	static const FLinearColor SovereignGold;

	/** Fire that stays (the guide: "fire: spreads and persists"): flames and embers over a patch of Radius round
	 *  Point on the surface facing Normal for Duration seconds, smoke rising off it. */
	void Burn(const FVector& Point, const FVector& Normal, float Radius, float Duration);
	int32 GetNumBurns() const { return Burns.Num(); }

	/** A blast went off (the moment it did, not when it was asked for): what shakes a camera and flashes a screen
	 *  listens here (ASOCharacter for the local player). Point, radius (cm). */
	DECLARE_MULTICAST_DELEGATE_TwoParams(FSOOnBlast, const FVector&, float);
	FSOOnBlast OnBlast;
	/** The lowest particle right now (tests: what landed on a floor stays on it). */
	float LowestParticleZ() const;

	/** Poison lying on the floor at Point for Duration seconds (glowing goo, bubbles, fumes), Delay seconds from now.
	 *  A splash onto a puddle that is still fresh adds nothing new. */
	void Pool(const FVector& Point, const FVector& Normal, float Radius, const FLinearColor& Color, float Delay, float Duration);
	int32 GetNumPools() const { return PoolMarks.Num(); }

	void Spawn(const FSOFxParticle& Particle);

	// --- The owner's VFX rules (docs/art/VFX_RULES.md, 2026-11-28) -------------------------------------------------
	/** How dense the LAYERS are (Spawn): 1 = the rules' "increase particle density by 300 %", 0 = none (every particle
	 *  as it was thrown). The dev console's SOFxDensity; a setting for a slower machine. */
	static float Density;
	/** The air bent by heat At for Life seconds: a shimmer about Size cm across, rising (an explosion's centre, a hot
	 *  barrel, a vent). Strength 1 = an explosion's. Held to a gun's point by Anchor. */
	void HeatHaze(const FVector& At, float Size, float Life, float Strength = 1.0f, float Delay = 0.0f, const FSOFxAnchor& Anchor = FSOFxAnchor());
	/** Smoke that lingers at a muzzle after sustained fire: wisps leaving it for Seconds and drifting off on the wind
	 *  (Amount 1 = a rifle's after a long burst). Each wisp starts at the muzzle wherever the gun is by then (Anchor). */
	void BarrelSmoke(const FVector& Muzzle, const FVector& Dir, float Seconds, float Amount, const FSOFxAnchor& Anchor = FSOFxAnchor());
	/** An ability CHARGING at At for Time seconds: motes of its light gathering from Radius round it, a core that
	 *  grows, dust drawn in along the ground under it. */
	void Charge(const FVector& At, float Radius, float Time, const FLinearColor& Color);
	/** What an ability leaves: dust hanging and settling over Radius, motes of its light drifting up, the air still
	 *  shimmering, a glow that dies slowly. Delay seconds from now. */
	void Aftermath(const FVector& At, float Radius, const FLinearColor& Color, float Delay = 0.0f);
	/** A shock passing: every loose particle within Radius of Point is thrown outward (Speed cm/s at the centre,
	 *  nothing at the rim): smoke, dust, embers, what an earlier blast left in the air. */
	void Push(const FVector& Point, float Radius, float Speed);
	/** The wind (cm/s): what smoke, dust, haze and light debris drift on. The weather sets it; a calm day's by default. */
	void SetWind(const FVector& InWind) { Wind = InWind; }
	FVector GetWind() const { return Wind; }
	/** Dust in the air round the eye, 0 none .. 1 (a level's own: a real player's controller turns it on). */
	void SetAir(float Amount) { AirAmount = Amount; }
	int32 GetNumHazes() const;
	/** (tests) How many of a kind are in the pool (bAliveOnly: not those still waiting their turn), how many clouds
	 *  still have fire in them, how many solid bits lie flat where they came to rest, how many lights are lit, and the
	 *  middle of a kind's alive ones. */
	int32 GetNumOfKind(ESOFxKind Kind, bool bAliveOnly = false) const;
	int32 GetNumBurning() const;
	int32 GetNumLying() const;
	int32 GetNumLights() const;
	FVector GetCentreOfKind(ESOFxKind Kind) const;

	int32 GetNumParticles() const { return Particles.Num(); }
	int32 PlasmaBolts = 0;
	int32 Slugs = 0;
	int32 GetNumDecals() const;
	int32 GetNumImpactsPlayed() const { return ImpactsPlayed; }

	/** What the system costs (the owner's guide: "the particles' cost at the busiest moment"): the last frame's work
	 *  on the game thread (ms: moving them and laying out their cards), the most alive at once, how many were dropped
	 *  for the cap since the world began. SOFxStats prints them. */
	float GetLastTickMs() const { return LastTickMs; }
	float GetPeakTickMs() const { return PeakTickMs; }
	int32 GetPeakParticles() const { return PeakParticles; }
	int32 GetDropped() const { return Dropped; }
	void ResetStats() { PeakTickMs = 0.0f; PeakParticles = 0; Dropped = 0; }

	/** Hard caps (past the particles' cap one of the furthest through its life gives way). */
	static constexpr int32 MaxParticles = 6000;
	static constexpr int32 MaxDecals = 64;

	//~ UTickableWorldSubsystem
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	bool EnsureHost();
	void AddDecal(const FVector& Point, const FVector& Normal, float Size = 4.5f);
	void FlashLight(const FVector& Point, float Intensity, const FLinearColor& Color, float Duration);

	struct FPendingImpact
	{
		FVector Point, Normal;
		FLinearColor Blood;
		float Delay;
		bool bFlesh, bDecal;
		ESurface Surface;
	};

	/** Fire burning on a patch: it breathes out flames, embers and smoke while it lives. Age runs from -Delay: nothing
	 *  burns before the blast that lights it has landed; at ignition the ground is scorched (Scorch = the decal's size). */
	struct FBurn
	{
		FVector Point, Normal;
		float Radius, Age, Life, Due;
		bool bLit;
		float Scorch;
	};
	TArray<FBurn> Burns;

	struct FPendingShake
	{
		FVector Point;
		float Radius, Delay;
	};
	TArray<FPendingShake> PendingShakes;

	struct FLightFlash
	{
		TWeakObjectPtr<UPointLightComponent> Light;
		float Age = 0.0f, Life = 0.0f, Peak = 0.0f;
	};

	struct FPendingLight
	{
		FVector Point;
		FLinearColor Color;
		float Intensity, Duration, Delay;
	};

	struct FPoolMark
	{
		FVector Point;
		float Radius;
		float Born;  // world time it was made
		float Until; // world time it is gone
	};
	TArray<FPoolMark> PoolMarks;

	struct FWarning
	{
		TWeakObjectPtr<UDecalComponent> Decal;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
		TWeakObjectPtr<const AActor> Follow;
		FVector Point = FVector::ZeroVector;
		FLinearColor Color = FLinearColor::White;
		float Radius = 100.0f, CosHalf = -1.0f, Yaw = 0.0f, YawOffset = 0.0f, Age = 0.0f, Time = 1.0f;
		bool bFollow = false;
	};
	struct FAimLine
	{
		TWeakObjectPtr<const AActor> Shooter, Target;
		FVector Offset = FVector::ZeroVector, End = FVector::ZeroVector;
		FLinearColor Color = FLinearColor::White;
		float Age = 0.0f, Time = 1.0f, Lock = 0.3f;
	};
	TArray<FAimLine> AimLines;
	TArray<FWarning> Warnings;
	TArray<TWeakObjectPtr<UDecalComponent>> FreeWarnings; // (their decals, kept for the next)
	void PlaceWarning(FWarning& W) const;

	TArray<FSOFxParticle> Particles;
	int32 DropCursor = 0;
	int32 Dropped = 0;
	int32 PeakParticles = 0;
	float LastTickMs = 0.0f;
	float PeakTickMs = 0.0f;
	TArray<FPendingImpact> Pending;
	TArray<FPendingLight> PendingLights;
	TArray<FLightFlash> Lights;
	TWeakObjectPtr<AActor> Host;
	TWeakObjectPtr<UInstancedStaticMeshComponent> Cards[static_cast<int32>(ESOFxKind::Count)];
	TArray<TWeakObjectPtr<UDecalComponent>> Decals;
	int32 NextDecal = 0;
	int32 NextLight = 0;
	int32 ImpactsPlayed = 0;
	FRandomStream Random{ 1337 };

	/** The pool's own add (Spawn lays a particle's layers on top of it). */
	void Add(const FSOFxParticle& Particle);
	/** While an effect that throws loose matter is being made (FLayers in the .cpp): Spawn gives each loose particle
	 *  its layers. */
	int32 Layering = 0;
	friend struct FSOFxLayers;
	FVector Wind = FVector(55.0f, 24.0f, 0.0f);
	float AirAmount = 0.0f;
	float AirDue = 0.0f;
	float Clock = 0.0f;
	struct FPendingPush
	{
		FVector Point;
		float Radius, Speed, Delay;
	};
	TArray<FPendingPush> PendingPushes;
	/** A secondary detonation: a small fireball of its own, Delay seconds from now. */
	void Pop(const FVector& At, const FVector& Normal, float Radius, float Delay);
	/** Light stepping out from a point in jagged chains (the rules: "electrical arcs"): Count of them, each reaching about
	 *  Reach cm, within Cone degrees of Normal; Hug 0..1 keeps them along the surface Normal faces. */
	void Arcs(const FVector& At, const FVector& Normal, float Reach, int32 Count, const FLinearColor& Color, float Delay = 0.0f, float Cone = 80.0f, float Hug = 0.0f);
	/** The air bent for an instant at one place (an energy gun's muzzle, a bolt landing): one pool of it, not a rising column. */
	void Shimmer(const FVector& At, float Size, float Life, float Strength, float Delay = 0.0f);
};

/** Open while an effect throws loose matter: every loose particle spawned meanwhile brings its layers. */
struct FSOFxLayers
{
	USOFxSubsystem* Fx;
	explicit FSOFxLayers(USOFxSubsystem* In) : Fx(In) { ++Fx->Layering; }
	~FSOFxLayers() { --Fx->Layering; }
};
