// The effect system on the owner's guide (2026-11-20, "effects aren't just visuals, they are communication"): what
// can be measured without a picture. A hit's surface is read from its names; each surface spawns its own impact;
// a casing lands on the floor under it and stays there; the hit kinds on a body spawn the shield's cells; fire left
// by a blast keeps breathing for its time.

#include "SOTestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "SOCharacter.h"
#include "SOFxSubsystem.h"
#include "SOLootLibrary.h"
#include "SOWeapon.h"

namespace
{
	FHitResult HitOn(SOTest::FTestWorld& W, const TCHAR* ActorName)
	{
		AActor* A = W.World->SpawnActor<AActor>();
		A->Rename(ActorName);
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(A);
		A->SetRootComponent(C);
		C->RegisterComponent();
		FHitResult H;
		H.Component = C;
		H.HitObjectHandle = FActorInstanceHandle(A);
		H.ImpactPoint = FVector(300, 0, 0);
		H.ImpactNormal = FVector::UpVector;
		return H;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOFxSurfaceTest, "ShatteredOrbit.Fx.SurfaceOfAHit", SOTest::Flags)
bool FSOFxSurfaceTest::RunTest(const FString& Parameters)
{
	SOTest::FTestWorld W;
	using ES = USOFxSubsystem::ESurface;
	TestEqual(TEXT("a grate is metal"), USOFxSubsystem::SurfaceOf(HitOn(W, TEXT("Catwalk_Grate_7"))), ES::Metal);
	TestEqual(TEXT("a wreck is metal"), USOFxSubsystem::SurfaceOf(HitOn(W, TEXT("MR_street_wreck_2"))), ES::Metal);
	TestEqual(TEXT("rubble is dirt"), USOFxSubsystem::SurfaceOf(HitOn(W, TEXT("Rubble_heap_3"))), ES::Dirt);
	TestEqual(TEXT("moss is grass"), USOFxSubsystem::SurfaceOf(HitOn(W, TEXT("Moss_cushion_1"))), ES::Grass);
	TestEqual(TEXT("a crate is wood"), USOFxSubsystem::SurfaceOf(HitOn(W, TEXT("Crate_wood_4"))), ES::Wood);
	TestEqual(TEXT("a puddle is water"), USOFxSubsystem::SurfaceOf(HitOn(W, TEXT("Puddle_5"))), ES::Water);
	TestEqual(TEXT("anything else is concrete"), USOFxSubsystem::SurfaceOf(HitOn(W, TEXT("Facade_block_9"))), ES::Concrete);
	TestEqual(TEXT("and the floor's footsteps read the same names"), USOFxSubsystem::SurfaceName(ES::Metal), FName(TEXT("metal")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOFxImpactsTest, "ShatteredOrbit.Fx.ImpactsPerSurfaceAndHitKinds", SOTest::Flags)
bool FSOFxImpactsTest::RunTest(const FString& Parameters)
{
	SOTest::FTestWorld W;
	USOFxSubsystem* Fx = W.World->GetSubsystem<USOFxSubsystem>();
	if (!TestNotNull(TEXT("fx subsystem"), Fx))
	{
		return false;
	}
	using ES = USOFxSubsystem::ESurface;
	int32 Before = Fx->GetNumParticles();
	for (const ES S : { ES::Concrete, ES::Metal, ES::Dirt, ES::Grass, ES::Wood, ES::Water })
	{
		Fx->Impact(FVector(500, 0, 100), FVector(-1, 0, 0), false, FLinearColor::Black, 0.0f, false, S);
		const int32 Spawned = Fx->GetNumParticles() - Before;
		TestTrue(FString::Printf(TEXT("surface %d spawns its own impact (%d particles)"), static_cast<int32>(S), Spawned), Spawned >= 8);
		Before = Fx->GetNumParticles();
	}
	// the hit kinds: a shield hit lights cells, a break throws more, a critical flares, a weak point bursts with a ring
	Fx->HitKind(FVector(500, 0, 100), FVector(-1, 0, 0), true, false, false, false, FLinearColor::Blue);
	const int32 ShieldHit = Fx->GetNumParticles() - Before;
	Before = Fx->GetNumParticles();
	Fx->HitKind(FVector(500, 0, 100), FVector(-1, 0, 0), true, true, false, false, FLinearColor::Blue);
	const int32 ShieldBroken = Fx->GetNumParticles() - Before;
	Before = Fx->GetNumParticles();
	Fx->HitKind(FVector(500, 0, 100), FVector(-1, 0, 0), false, false, true, false, FLinearColor::Red);
	const int32 Crit = Fx->GetNumParticles() - Before;
	Before = Fx->GetNumParticles();
	Fx->HitKind(FVector(500, 0, 100), FVector(-1, 0, 0), false, false, false, true, FLinearColor::Yellow);
	const int32 Weak = Fx->GetNumParticles() - Before;
	TestTrue(FString::Printf(TEXT("a shield hit lights the cells (%d)"), ShieldHit), ShieldHit >= 8);
	TestTrue(FString::Printf(TEXT("a shield broken throws more (%d > %d)"), ShieldBroken, ShieldHit), ShieldBroken > ShieldHit);
	TestTrue(FString::Printf(TEXT("a critical flares with lines out (%d)"), Crit), Crit >= 7);
	TestTrue(FString::Printf(TEXT("a weak point bursts with more and a ring (%d > %d)"), Weak, Crit), Weak > Crit);
	// a blast on the ground leaves fire that breathes for its time
	Before = Fx->GetNumParticles();
	Fx->Blast(FVector(800, 0, 0), FVector::UpVector, 150.0f, USOFxSubsystem::EBlast::Fire, FLinearColor(1.0f, 0.7f, 0.3f));
	TestTrue(TEXT("a grenade's blast leaves a fire"), Fx->GetNumBurns() == 1);
	W.Run(1.0f);
	const int32 AfterASecond = Fx->GetNumParticles();
	W.Run(0.5f);
	TestTrue(TEXT("the fire keeps breathing out flames"), Fx->GetNumParticles() > 0 && Fx->GetNumBurns() == 1);
	W.Run(2.0f);
	TestTrue(TEXT("and dies down when its time is up"), Fx->GetNumBurns() == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOFxCasingTest, "ShatteredOrbit.Fx.CasingsLandOnTheFloor", SOTest::Flags)
bool FSOFxCasingTest::RunTest(const FString& Parameters)
{
	SOTest::FTestWorld W;
	USOFxSubsystem* Fx = W.World->GetSubsystem<USOFxSubsystem>();
	if (!TestNotNull(TEXT("fx subsystem"), Fx))
	{
		return false;
	}
	// thrown from a port 1.2 m up with a floor at 20 cm: it arcs, lands, bounces and comes to rest on the floor
	for (int32 i = 0; i < 5; ++i)
	{
		Fx->Casing(FVector(0, 0, 120), FVector::RightVector, FVector::UpVector, FVector::ZeroVector, 1.0f, 20.0f);
	}
	TestTrue(TEXT("casings in the air"), Fx->GetNumParticles() >= 5);
	W.Run(1.2f);
	TestTrue(FString::Printf(TEXT("after 1.2 s nothing is under the floor (lowest %.1f)"), Fx->LowestParticleZ()), Fx->LowestParticleZ() >= 19.5f);
	TestTrue(FString::Printf(TEXT("and they have come down to it (lowest %.1f)"), Fx->LowestParticleZ()), Fx->LowestParticleZ() <= 21.0f);
	return true;
}

// --- The owner's VFX rules (docs/art/VFX_RULES.md, 2026-11-28): what of them can be measured without a picture ----------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOFxStagedBlastTest, "ShatteredOrbit.Fx.ABlastIsStaged", SOTest::Flags)
bool FSOFxStagedBlastTest::RunTest(const FString& Parameters)
{
	// "Multiple staged explosion events instead of a single burst: initial flash, fireball, pressure wave, debris burst,
	// secondary detonations, lingering smoke"; "dynamic heat distortion"; "dynamic lighting"; "debris remains active".
	SOTest::FTestWorld W;
	USOFxSubsystem* Fx = W.World->GetSubsystem<USOFxSubsystem>();
	if (!TestNotNull(TEXT("fx subsystem"), Fx))
	{
		return false;
	}
	USOFxSubsystem::Density = 1.0f;
	W.AddBox(FVector(-3000, -3000, -100), FVector(3000, 3000, 0));
	// a rocket's blast on the ground, landing 0.3 s from now
	Fx->Blast(FVector(800, 0, 0), FVector::UpVector, 300.0f, USOFxSubsystem::EBlast::Fire, FLinearColor(1.0f, 0.7f, 0.3f), 0.3f);
	W.Run(0.15f);
	TestEqual(TEXT("nothing of it burns before the round lands"), Fx->GetNumBurning(), 0);
	TestEqual(TEXT("nor is anything thrown"), Fx->GetNumOfKind(ESOFxKind::Chunk, true), 0);
	W.Run(0.25f);   // (0.1 s after it landed)
	TestTrue(FString::Printf(TEXT("the fireball is a body of fire: clouds with fire in them (%d)"), Fx->GetNumBurning()), Fx->GetNumBurning() >= 12);
	TestTrue(FString::Printf(TEXT("the debris is in the air: solid bits (%d)"), Fx->GetNumOfKind(ESOFxKind::Chunk, true)), Fx->GetNumOfKind(ESOFxKind::Chunk, true) >= 20);
	TestTrue(FString::Printf(TEXT("the air is bent: by the heat and by the pressure (%d)"), Fx->GetNumOfKind(ESOFxKind::Haze, true)), Fx->GetNumOfKind(ESOFxKind::Haze, true) >= 3);
	TestTrue(FString::Printf(TEXT("it has its own light (%d lit)"), Fx->GetNumLights()), Fx->GetNumLights() >= 1);
	const int32 Waiting = Fx->GetNumOfKind(ESOFxKind::Smoke) - Fx->GetNumOfKind(ESOFxKind::Smoke, true);
	TestTrue(FString::Printf(TEXT("and more of it is still to come: the column, the secondary detonations (%d waiting)"), Waiting), Waiting >= 12);
	W.Run(3.0f);
	TestTrue(FString::Printf(TEXT("three seconds on its smoke still stands (%d clouds)"), Fx->GetNumOfKind(ESOFxKind::Smoke, true)), Fx->GetNumOfKind(ESOFxKind::Smoke, true) >= 12);
	TestTrue(FString::Printf(TEXT("and its debris lies where it fell (%d bits)"), Fx->GetNumLying()), Fx->GetNumLying() >= 8);
	// (a cloud's middle may hang a hand's breadth into the ground it lies on; nothing has fallen through it)
	TestTrue(FString::Printf(TEXT("nothing has fallen through the ground (lowest %.1f)"), Fx->LowestParticleZ()), Fx->LowestParticleZ() >= -40.0f);
	// a bigger charge is a bigger blast: more of everything ("scale explosion size dynamically according to damage")
	SOTest::FTestWorld W2;
	USOFxSubsystem* Small = W2.World->GetSubsystem<USOFxSubsystem>();
	Small->Blast(FVector(800, 0, 0), FVector::UpVector, 100.0f, USOFxSubsystem::EBlast::Fire, FLinearColor(1.0f, 0.7f, 0.3f));
	SOTest::FTestWorld W3;
	USOFxSubsystem* Big = W3.World->GetSubsystem<USOFxSubsystem>();
	Big->Blast(FVector(800, 0, 0), FVector::UpVector, 500.0f, USOFxSubsystem::EBlast::Fire, FLinearColor(1.0f, 0.7f, 0.3f));
	TestTrue(FString::Printf(TEXT("a 5 m blast throws more than a 1 m one (%d against %d)"), Big->GetNumParticles(), Small->GetNumParticles()),
		Big->GetNumParticles() > Small->GetNumParticles() * 3 / 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOFxLayersTest, "ShatteredOrbit.Fx.LooseMatterComesInLayers", SOTest::Flags)
bool FSOFxLayersTest::RunTest(const FString& Parameters)
{
	// "Increase particle density by 300 %", "layered particles with different sizes, speeds, and lifetimes".
	using ES = USOFxSubsystem::ESurface;
	int32 Bare = 0, Layered = 0;
	{
		SOTest::FTestWorld W;
		USOFxSubsystem* Fx = W.World->GetSubsystem<USOFxSubsystem>();
		USOFxSubsystem::Density = 0.0f;
		for (const ES S : { ES::Concrete, ES::Metal, ES::Dirt, ES::Wood })
		{
			Fx->Impact(FVector(500, 0, 100), FVector(-1, 0, 0), false, FLinearColor::Black, 0.0f, false, S);
		}
		Bare = Fx->GetNumParticles();
	}
	{
		SOTest::FTestWorld W;
		USOFxSubsystem* Fx = W.World->GetSubsystem<USOFxSubsystem>();
		USOFxSubsystem::Density = 1.0f;
		for (const ES S : { ES::Concrete, ES::Metal, ES::Dirt, ES::Wood })
		{
			Fx->Impact(FVector(500, 0, 100), FVector(-1, 0, 0), false, FLinearColor::Black, 0.0f, false, S);
		}
		Layered = Fx->GetNumParticles();
	}
	USOFxSubsystem::Density = 1.0f;
	TestTrue(FString::Printf(TEXT("four impacts throw %d particles in layers against %d bare: three times and more"), Layered, Bare), Layered >= Bare * 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOFxShockAndWindTest, "ShatteredOrbit.Fx.ShockAndWindMoveWhatHangs", SOTest::Flags)
bool FSOFxShockAndWindTest::RunTest(const FString& Parameters)
{
	// "Shockwave ring affecting particles ... and debris", "debris remains active after explosions", "wind affects
	// smoke, dust, fog, and debris".
	SOTest::FTestWorld W;
	USOFxSubsystem* Fx = W.World->GetSubsystem<USOFxSubsystem>();
	if (!TestNotNull(TEXT("fx subsystem"), Fx))
	{
		return false;
	}
	Fx->SetWind(FVector::ZeroVector);
	// smoke standing in the air, a lump thrown that comes to rest on a floor
	for (int32 i = 0; i < 6; ++i)
	{
		FSOFxParticle S;
		S.Kind = ESOFxKind::Smoke;
		S.Position = FVector(300.0f, (i - 2.5f) * 10.0f, 100.0f);
		S.Life = 20.0f;
		S.Size0 = S.Size1 = 60.0f;
		S.Intensity0 = S.Intensity1 = 0.5f;
		Fx->Spawn(S);
	}
	FSOFxParticle Lump;
	Lump.Kind = ESOFxKind::Chunk;
	Lump.Position = FVector(260.0f, 0.0f, 60.0f);
	Lump.Velocity = FVector(0.0f, 0.0f, -50.0f);
	Lump.Gravity = 980.0f;
	Lump.Life = 20.0f;
	Lump.Size0 = Lump.Size1 = 6.0f;
	Lump.FloorZ = 2.0f;
	Lump.Bounce = 0.3f;
	Fx->Spawn(Lump);
	W.Run(1.5f);
	TestEqual(TEXT("the lump has come to rest and lies flat"), Fx->GetNumLying(), 1);
	const FVector Before = Fx->GetCentreOfKind(ESOFxKind::Smoke);
	TestTrue(FString::Printf(TEXT("the smoke stands where it was put with no wind (%.0f cm off)"), FVector::Dist(Before, FVector(300, 0, 100))), FVector::Dist(Before, FVector(300, 0, 100)) < 8.0f);
	// a shock from the near side: the smoke is thrown away from it, the lump is in the air again
	Fx->Push(FVector(200.0f, 0.0f, 20.0f), 400.0f, 900.0f);
	W.Run(0.05f);
	TestEqual(TEXT("the shock lifted the lump off the ground"), Fx->GetNumLying(), 0);
	W.Run(0.25f);
	const FVector After = Fx->GetCentreOfKind(ESOFxKind::Smoke);
	TestTrue(FString::Printf(TEXT("and threw the smoke outward (%.0f cm further from it)"), After.X - Before.X), After.X - Before.X > 15.0f);
	W.Run(2.5f);
	TestEqual(TEXT("the lump has landed again and lies there"), Fx->GetNumLying(), 1);
	// the wind: smoke leans on it, a heavy spark does not
	Fx->SetWind(FVector(0.0f, 220.0f, 0.0f));
	const float SmokeY = static_cast<float>(Fx->GetCentreOfKind(ESOFxKind::Smoke).Y);
	FSOFxParticle Spark;
	Spark.Kind = ESOFxKind::Streak;
	Spark.Position = FVector(300.0f, 0.0f, 400.0f);
	Spark.Velocity = FVector(60.0f, 0.0f, 0.0f);
	Spark.Gravity = 200.0f;
	Spark.Life = 5.0f;
	Fx->Spawn(Spark);
	W.Run(1.5f);
	TestTrue(FString::Printf(TEXT("the wind carries the smoke (%.0f cm in a second and a half)"), Fx->GetCentreOfKind(ESOFxKind::Smoke).Y - SmokeY), Fx->GetCentreOfKind(ESOFxKind::Smoke).Y - SmokeY > 100.0f);
	TestTrue(FString::Printf(TEXT("and not a spark (%.0f cm)"), Fx->GetCentreOfKind(ESOFxKind::Streak).Y), FMath::Abs(Fx->GetCentreOfKind(ESOFxKind::Streak).Y) < 5.0f);
	Fx->SetWind(FVector(55.0f, 24.0f, 0.0f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOFxHotBarrelTest, "ShatteredOrbit.Fx.AHotBarrelShimmersAndSmokes", SOTest::Flags)
bool FSOFxHotBarrelTest::RunTest(const FString& Parameters)
{
	// "Heat haze around automatic weapons", "lingering smoke after sustained firing", "shell casings with physically
	// simulated movement"; an energy weapon's "electrical arcs", "plasma distortion", "secondary particle events on impact".
	SOTest::FTestWorld W;
	W.AddBox(FVector(-9000, -9000, -100), FVector(9000, 9000, 0));
	ASOCharacter* Player = W.SpawnCharacter(FVector(0, 0, 0));
	USOFxSubsystem* Fx = W.World->GetSubsystem<USOFxSubsystem>();
	if (!TestNotNull(TEXT("player"), Player) || !TestNotNull(TEXT("effects"), Fx))
	{
		return false;
	}
	if (SOTest::PlayerBodyMissing(*this))
	{
		return true;
	}
	FRandomStream Rng(11);
	Player->EquipInstance(USOLootLibrary::MakeWeapon(TEXT("rifle"), 2, 20, Rng));
	W.Run(0.4f);
	ASOWeapon* Rifle = Player->GetWeapon();
	if (!TestNotNull(TEXT("the rifle"), Rifle))
	{
		return false;
	}
	Rifle->SetAmmo(30, 120);
	TestEqual(TEXT("a cold barrel"), Rifle->GetBarrelHeat(), 0.0f);
	// one round: a casing in the air, no haze, no smoke to speak of
	Rifle->StartFire();
	W.Run(0.05f);
	Rifle->StopFire();
	TestTrue(FString::Printf(TEXT("a round throws its casing: a solid bit of brass (%d)"), Fx->GetNumOfKind(ESOFxKind::Chunk)), Fx->GetNumOfKind(ESOFxKind::Chunk) >= 1);
	TestTrue(FString::Printf(TEXT("one round barely warms it (%.2f)"), Rifle->GetBarrelHeat()), Rifle->GetBarrelHeat() < 0.2f);
	W.Run(1.5f);
	// two seconds of fire: the barrel is hot, the air over it shimmers
	Rifle->SetAmmo(30, 120);
	Rifle->StartFire();
	W.Run(2.0f);
	TestTrue(FString::Printf(TEXT("two seconds of fire heat the barrel (%.2f)"), Rifle->GetBarrelHeat()), Rifle->GetBarrelHeat() > 0.75f);
	TestTrue(FString::Printf(TEXT("and the air over it shimmers (%d pools of haze)"), Fx->GetNumOfKind(ESOFxKind::Haze)), Fx->GetNumOfKind(ESOFxKind::Haze) >= 3);
	Rifle->StopFire();
	W.Run(0.4f);
	// (the wisps leave it one after another for a second and more: those still to come are waiting their turn)
	const int32 Wisps = Fx->GetNumOfKind(ESOFxKind::Smoke) - Fx->GetNumOfKind(ESOFxKind::Smoke, true);
	TestTrue(FString::Printf(TEXT("the trigger let go, smoke leaves the muzzle (%d wisps still to come)"), Wisps), Wisps >= 3);
	W.Run(6.0f);
	TestTrue(FString::Printf(TEXT("and the barrel cools (%.2f)"), Rifle->GetBarrelHeat()), Rifle->GetBarrelHeat() < 0.3f);

	// an energy weapon: its bolt lands with arcs along the surface and secondary events a moment after
	const int32 StreaksBefore = Fx->GetNumOfKind(ESOFxKind::Streak);
	const int32 HazeBefore = Fx->GetNumOfKind(ESOFxKind::Haze);
	Fx->PlasmaImpact(FVector(600, 0, 100), FVector(-1, 0, 0), FLinearColor(0.3f, 0.8f, 1.0f), 1.0f);
	const int32 Streaks = Fx->GetNumOfKind(ESOFxKind::Streak) - StreaksBefore;
	TestTrue(FString::Printf(TEXT("plasma landing arcs along the surface and spits (%d strokes)"), Streaks), Streaks >= 12);
	TestTrue(TEXT("and bends the air where it bursts"), Fx->GetNumOfKind(ESOFxKind::Haze) > HazeBefore);
	const int32 Waiting = Fx->GetNumOfKind(ESOFxKind::Glow) - Fx->GetNumOfKind(ESOFxKind::Glow, true);
	TestTrue(FString::Printf(TEXT("its secondary events are still to come (%d waiting)"), Waiting), Waiting >= 3);
	// an ability's phases: its charge gathers, its aftermath lingers
	const int32 Before = Fx->GetNumParticles();
	Fx->Charge(FVector(0, 600, 100), 150.0f, 0.6f, FLinearColor(0.3f, 0.8f, 1.0f));
	TestTrue(FString::Printf(TEXT("a charge gathers its light (%d particles)"), Fx->GetNumParticles() - Before), Fx->GetNumParticles() - Before >= 30);
	W.Run(1.0f);
	Fx->Aftermath(FVector(0, 600, 0), 300.0f, FLinearColor(0.3f, 0.8f, 1.0f));
	W.Run(1.5f);
	TestTrue(FString::Printf(TEXT("a second and a half on its aftermath still hangs there (%d clouds, %d motes)"), Fx->GetNumOfKind(ESOFxKind::Smoke, true), Fx->GetNumOfKind(ESOFxKind::Glow, true)),
		Fx->GetNumOfKind(ESOFxKind::Smoke, true) >= 5 && Fx->GetNumOfKind(ESOFxKind::Glow, true) >= 5);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
