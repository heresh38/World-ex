// The inspect (the owner, 2026-11-24, a video of first-person guns: "its satisfying animations"; ASOWeapon::StartInspect,
// SOReload::BuildInspect): the gun brought up and looked over, its manual of arms worked as a shooter checks a gun, both
// hands on it (ShatteredOrbit.Hold.AlwaysInHand and ShatteredOrbit.Body.HumanRange measure it in every gun). Here what it
// does: each manual of arms works its own part, nothing is loaded or spent, a shot or a reload waits for the gun to be
// back in the hands' hold, and the reload key on a gun with nothing to load looks it over.

#include "SOTestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "SOCharacter.h"
#include "SOGunRigComponent.h"
#include "SOViewmodelComponent.h"
#include "SOInventoryComponent.h"
#include "SOLootLibrary.h"
#include "SOLootTypes.h"
#include "SOPlayerState.h"
#include "SOReload.h"
#include "SOWeapon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOInspectTest, "ShatteredOrbit.Weapon.InspectChecksTheGun", SOTest::Flags)
bool FSOInspectTest::RunTest(const FString& Parameters)
{
	if (SOTest::PlayerBodyMissing(*this))
	{
		return true;
	}
	SOTest::FTestWorld W;
	W.AddBox(FVector(-20000, -20000, -100), FVector(20000, 20000, 0));
	ASOCharacter* Player = W.SpawnCharacter(FVector(0, 0, 0));
	if (!TestNotNull(TEXT("player"), Player))
	{
		return false;
	}
	APlayerController* PC = W.World->SpawnActor<APlayerController>();
	PC->SetAsLocalPlayerController();
	FActorSpawnParameters StateParams;
	StateParams.bDeferConstruction = true;
	ASOPlayerState* PS = W.World->SpawnActor<ASOPlayerState>(ASOPlayerState::StaticClass(), FTransform::Identity, StateParams);
	PS->GetInventory()->bPersist = false;
	PS->FinishSpawning(FTransform::Identity);
	PC->PlayerState = PS;
	PC->Possess(Player);

	// one gun of each manual of arms, and what its check moves (the part, and how far at the least)
	struct FCase
	{
		const TCHAR* Arch;
		const TCHAR* Part;
		float Least;
	};
	const FCase Cases[] = {
		{ TEXT("pistol"), TEXT("slide"), 0.015f }, { TEXT("rifle"), TEXT("bolt"), 0.02f }, { TEXT("carbine"), TEXT("charge"), 0.02f },
		{ TEXT("pump"), TEXT("pump"), 0.02f }, { TEXT("bolt"), TEXT("boltRot"), 0.8f }, { TEXT("revolver"), TEXT("crane"), 1.0f },
		{ TEXT("auto"), TEXT("mag"), 0.008f }, { TEXT("sniper"), TEXT("hatch"), 0.4f }, { TEXT("sidearm"), TEXT("hatch"), 0.4f },
		{ TEXT("brood"), TEXT("hatch"), 0.3f }, { TEXT("skr_rifle"), TEXT("mag"), 0.008f },
	};
	FRandomStream Rng(7);
	for (const FCase& Case : Cases)
	{
		Player->SetActorLocation(FVector(0.0f, 0.0f, 92.0f));
		PC->SetControlRotation(FRotator::ZeroRotator);
		ASOWeapon* Gun = Player->EquipInstance(USOLootLibrary::MakeWeapon(FName(Case.Arch), 2, 20, Rng));
		W.Run(0.8f);
		if (!TestNotNull(FString::Printf(TEXT("%s in the hands"), Case.Arch), Gun))
		{
			continue;
		}
		const int32 Mag = Gun->GetMag(), Reserve = Gun->GetReserve();
		Gun->StartInspect();
		TestTrue(FString::Printf(TEXT("%s: the inspect begins"), Case.Arch), Gun->IsInspecting());
		float Moved = 0.0f;
		bool bLeftShown = false, bRightShown = false;
		float Seconds = 0.0f;
		W.Run(5.0f, [&]()
		{
			const FSOReloadPose& P = Gun->GetPose();
			const FString Part = Case.Part;
			const float V = Part == TEXT("slide") ? P.Slide : Part == TEXT("bolt") ? P.Bolt : Part == TEXT("charge") ? P.Charge : Part == TEXT("pump") ? P.Pump
				: Part == TEXT("boltRot") ? -P.BoltRot : Part == TEXT("crane") ? -P.Crane : Part == TEXT("mag") ? -P.Mag[1] : FMath::Abs(P.Hatch);
			Moved = FMath::Max(Moved, V);
			// (where the gun is held to be looked at is a SHOW now, as a reload's: the pose's "show" channel names it)
			static const FName NLookLeft(TEXT("look_left")), NLookRight(TEXT("look_right"));
			bLeftShown |= P.bShow && (P.ShowA == NLookLeft || P.ShowB == NLookLeft);
			bRightShown |= P.bShow && (P.ShowA == NLookRight || P.ShowB == NLookRight);
			if (Gun->IsInspecting())
			{
				Seconds += SOTest::Dt;
			}
		});
		TestTrue(FString::Printf(TEXT("%s: its %s is worked (%.3f, at least %.3f)"), Case.Arch, Case.Part, Moved, Case.Least), Moved >= Case.Least);
		TestTrue(FString::Printf(TEXT("%s: the gun is shown from its left, then turned over and shown from its right"), Case.Arch), bLeftShown && bRightShown);
		TestTrue(FString::Printf(TEXT("%s: it lasts a look, not a flick (%.2f s)"), Case.Arch, Seconds), Seconds > 2.0f && Seconds < 4.5f);
		TestFalse(FString::Printf(TEXT("%s: over by itself"), Case.Arch), Gun->IsInspecting());
		TestTrue(FString::Printf(TEXT("%s: nothing loaded or spent (%d / %d, was %d / %d)"), Case.Arch, Gun->GetMag(), Gun->GetReserve(), Mag, Reserve),
			Gun->GetMag() == Mag && Gun->GetReserve() == Reserve);
	}

	// a shot cuts it short: the gun back in the hands' hold first (no round while it is on its way), then the shot
	{
		ASOWeapon* Gun = Player->EquipInstance(USOLootLibrary::MakeWeapon(TEXT("rifle"), 2, 20, Rng));
		W.Run(0.8f);
		if (TestNotNull(TEXT("rifle in the hands"), Gun))
		{
			const int32 Mag = Gun->GetMag();
			Gun->StartInspect();
			W.Run(1.0f);
			Gun->StartFire();
			TestTrue(TEXT("the shot cuts the inspect short: the gun is on its way back"), Gun->IsInspecting());
			W.Run(ASOWeapon::InspectReturnTime * 0.6f);
			TestEqual(TEXT("no round leaves while the gun comes back into the hands"), Gun->GetMag(), Mag);
			W.Run(0.3f);
			Gun->StopFire();
			TestFalse(TEXT("the gun is back in the hands' hold"), Gun->IsInspecting());
			TestTrue(FString::Printf(TEXT("then the shot (%d of %d left)"), Gun->GetMag(), Mag), Gun->GetMag() < Mag);
		}
	}

	// a reload asked for during it waits for the gun to come back, then begins
	{
		ASOWeapon* Gun = Player->GetWeapon();
		if (TestNotNull(TEXT("the rifle still in the hands"), Gun))
		{
			W.Run(0.5f);
			Gun->SetAmmo(3, 120);
			Gun->StartInspect();
			W.Run(0.8f);
			Gun->StartReload();
			TestFalse(TEXT("no reload while the gun is turned to be looked at"), Gun->IsReloading());
			W.Run(ASOWeapon::InspectReturnTime + 0.1f);
			TestFalse(TEXT("the inspect is over"), Gun->IsInspecting());
			TestTrue(TEXT("and the reload has begun"), Gun->IsReloading());
			W.Run(Gun->GetReloadDuration() + 0.3f);
		}
	}

	// the reload key on a gun with nothing to load looks it over (the pad's way to the inspect)
	{
		ASOWeapon* Gun = Player->GetWeapon();
		if (TestNotNull(TEXT("the rifle in the hands for the reload key"), Gun))
		{
			Gun->SetAmmo(Gun->GetStats().Mag, 120);
			W.Run(0.3f);
			Player->HandleReload();
			Player->HandleReloadReleased();
			TestTrue(TEXT("the reload key on a full gun inspects it"), Gun->IsInspecting());
			TestFalse(TEXT("and does not reload it"), Gun->IsReloading());
			Player->HandleAimPressed();
			W.Run(ASOWeapon::InspectReturnTime + 0.1f);
			TestFalse(TEXT("the sights cut it short"), Gun->IsInspecting());
			Player->HandleAimReleased();
		}
	}
	return true;
}

// The inspect is SEEN (the owner, 2026-11-28: "the inspect animations need major updates as the player tilts the gun
// the wrong way and is not seeable to the player, gun should tilt so player sees the gun on the left side of the screen
// like in reloads"; and, of the old one: "some guns like the ak are very good inspect animation but others are the
// opposite"). Every kind of gun, from its holder's own eyes, through the whole of its inspect: most of the gun in the
// picture all the way (points through its bounds), its LEFT flank turned to the eyes first and then its top and right,
// and both hands in the picture. Until the inspect was laid in the reload's shows the gun was turned whole from its
// ready hold: a rifle showed its flank, a gun with a deep stock its butt, a heavy one its back plate, and a handgun
// was held out at arm's length with the forearm across the picture.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOInspectSeenTest, "ShatteredOrbit.Weapon.InspectIsSeen", SOTest::Flags)
bool FSOInspectSeenTest::RunTest(const FString& Parameters)
{
	if (SOTest::PlayerBodyMissing(*this))
	{
		return true;
	}
	SOTest::FTestWorld W;
	W.AddBox(FVector(-20000, -20000, -100), FVector(20000, 20000, 0));
	ASOCharacter* Player = W.SpawnCharacter(FVector(0, 0, 0));
	if (!TestNotNull(TEXT("player"), Player))
	{
		return false;
	}
	APlayerController* PC = W.World->SpawnActor<APlayerController>();
	PC->SetAsLocalPlayerController();
	FActorSpawnParameters StateParams;
	StateParams.bDeferConstruction = true;
	ASOPlayerState* PS = W.World->SpawnActor<ASOPlayerState>(ASOPlayerState::StaticClass(), FTransform::Identity, StateParams);
	PS->GetInventory()->bPersist = false;
	PS->FinishSpawning(FTransform::Identity);
	PC->PlayerState = PS;
	PC->Possess(Player);
	PC->SetControlRotation(FRotator::ZeroRotator);
	Player->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Player->SetViewMode(ESOViewMode::FirstPerson);
	auto Face = [&]() { Player->FaceRotation(PC->GetControlRotation(), SOTest::Dt); };
	FString Only;
	FParse::Value(FCommandLine::Get(), TEXT("SOInspectOnly="), Only, false);
	// (-SOInspectGeom: where the gun, the camera and both arms' joints are, every few frames, in the camera's own frame:
	// for working a look out on paper)
	const bool bGeom = FParse::Param(FCommandLine::Get(), TEXT("SOInspectGeom"));
	FRandomStream Rng(23);
	// (every gun there is: the owner, of the old inspect: "some guns like the ak are very good ... but others are the
	// opposite")
	TArray<FString> Names;
	if (const USOLootTables* Tables = USOLootLibrary::GetTables())
	{
		for (const FSOArchetypeEntry& Entry : Tables->Archetypes)
		{
			Names.Add(Entry.Id.ToString());
		}
	}
	TestTrue(TEXT("every gun's inspect is looked at"), Names.Num() >= 30);
	for (const FString& Name : Names)
	{
		const TCHAR* Arch = *Name;
		if (!Only.IsEmpty() && !(TEXT(",") + Only + TEXT(",")).Contains(FString(TEXT(",")) + Arch + TEXT(",")))
		{
			continue;
		}
		Player->SetActorLocation(FVector(0.0f, 0.0f, 92.0f));
		PC->SetControlRotation(FRotator::ZeroRotator);
		ASOWeapon* Gun = Player->EquipInstance(USOLootLibrary::MakeWeapon(FName(Arch), 2, 20, Rng));
		if (!TestNotNull(FString::Printf(TEXT("%s in the hands"), Arch), Gun))
		{
			continue;
		}
		W.Run(1.0f, [&]() { Player->MarkCombat(); Face(); });
		const USOGunRigComponent* Rig = Gun->GetRig();
		if (!Rig || !Rig->IsBuilt() || !Player->GetViewmodel())
		{
			continue;
		}
		if (bGeom)
		{
			const FBox Box = Rig->GetRigBounds();
			AddInfo(FString::Printf(TEXT("INSPECTBOX %s min %.1f %.1f %.1f max %.1f %.1f %.1f fov %.1f"), Arch, Box.Min.X, Box.Min.Y, Box.Min.Z, Box.Max.X, Box.Max.Y, Box.Max.Z,
				Player->GetCamera()->FieldOfView));
		}
		Gun->StartInspect();
		int32 Frames = 0, Left = 0, Right = 0, HandsIn = 0;
		float ShareSum = 0.0f, ShareLeast = 100.0f, SideLo = 180.0f, SideHi = -180.0f;
		FVector2D MidLo(9.0, 9.0), MidHi(-9.0, -9.0);
		W.Run(5.0f, [&]()
		{
			Face();
			// (the middle of it: the gun is on its way up from the hold before, and back down into it after)
			if (!Gun->IsInspecting() || Gun->GetReloadProgress() < 0.14f || Gun->GetReloadProgress() > 0.86f)
			{
				return;
			}
			const FTransform Cam = Player->GetCamera()->GetComponentTransform();
			const float TanX = FMath::Tan(FMath::DegreesToRadians(Player->GetCamera()->FieldOfView * 0.5f)), TanY = TanX * 9.0f / 16.0f;
			auto InFrame = [&](const FVector& World)
			{
				const FVector P = Cam.InverseTransformPosition(World);
				return P.X > 1.0 ? FVector2D(0.5 + 0.5 * (P.Y / P.X) / TanX, 0.5 - 0.5 * (P.Z / P.X) / TanY) : FVector2D(9.0, 9.0);
			};
			const FBox B = Rig->GetRigBounds();
			const FTransform T = Player->GetViewmodel()->GetComponentTransform();
			int32 In = 0, All = 0;
			for (int32 i = 0; i <= 15; ++i)
			{
				for (int32 j = 0; j <= 2; ++j)
				{
					for (int32 k = 0; k <= 2; ++k)
					{
						const FVector2D At = InFrame(T.TransformPosition(FVector(FMath::Lerp(B.Min.X, B.Max.X, i / 15.0), FMath::Lerp(B.Min.Y, B.Max.Y, j / 2.0),
							FMath::Lerp(B.Min.Z, B.Max.Z, k / 2.0))));
						++All;
						In += At.X >= 0.0 && At.X <= 1.0 && At.Y >= 0.0 && At.Y <= 1.0 ? 1 : 0;
					}
				}
			}
			const float Share = 100.0f * In / FMath::Max(All, 1);
			ShareSum += Share;
			ShareLeast = FMath::Min(ShareLeast, Share);
			// which side of the gun the eye is on: 0 above it, 90 on its left, -90 on its right (the rig: +Y its right, +Z up)
			const FVector Eye = Rig->GetComponentTransform().InverseTransformPosition(Cam.GetLocation());
			const float Side = FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(-Eye.Y), static_cast<float>(Eye.Z)));
			SideLo = FMath::Min(SideLo, Side);
			SideHi = FMath::Max(SideHi, Side);
			Left += Side >= 45.0f ? 1 : 0;
			Right += Side <= 10.0f ? 1 : 0;
			const FVector2D Mid = InFrame(T.TransformPosition(FVector(B.GetCenter().X, 0.0, B.GetCenter().Z)));
			MidLo = FVector2D(FMath::Min(MidLo.X, Mid.X), FMath::Min(MidLo.Y, Mid.Y));
			MidHi = FVector2D(FMath::Max(MidHi.X, Mid.X), FMath::Max(MidHi.Y, Mid.Y));
			// both hands in the picture: the top of the firing fist, and the support hand's wrist
			const USkeletalMeshComponent* Body = Player->GetMesh();
			const FVector2D Fist = InFrame(Body->GetBoneLocation(TEXT("index_01_R"))), Support = InFrame(Body->GetBoneLocation(TEXT("hand_L")));
			HandsIn += Fist.Y <= 1.02 && Fist.X >= 0.0 && Fist.X <= 1.0 && Support.Y <= 1.04 && Support.X >= -0.02 && Support.X <= 1.0 ? 1 : 0;
			if (bGeom && Frames % 5 == 0)
			{
				auto C = [&](const FVector& World) { const FVector P = Cam.InverseTransformPosition(World); return FString::Printf(TEXT("%.1f %.1f %.1f"), P.X, P.Y, P.Z); };
				auto D = [&](const FVector& World) { const FVector P = Cam.InverseTransformVectorNoScale(World); return FString::Printf(TEXT("%.3f %.3f %.3f"), P.X, P.Y, P.Z); };
				AddInfo(FString::Printf(TEXT("INSPECTGEOM %s p %.3f share %.0f side %.0f o %s x %s z %s shR %s shL %s elR %s elL %s wrR %s wrL %s"), Arch, Gun->GetReloadProgress(), Share, Side,
					*C(T.GetLocation()), *D(T.GetUnitAxis(EAxis::X)), *D(T.GetUnitAxis(EAxis::Z)), *C(Body->GetBoneLocation(TEXT("upperarm_R"))), *C(Body->GetBoneLocation(TEXT("upperarm_L"))),
					*C(Body->GetBoneLocation(TEXT("forearm_R"))), *C(Body->GetBoneLocation(TEXT("forearm_L"))), *C(Body->GetBoneLocation(TEXT("hand_R"))), *C(Body->GetBoneLocation(TEXT("hand_L")))));
			}
			++Frames;
		});
		const float Mean = Frames > 0 ? ShareSum / Frames : 0.0f;
		const float LeftShare = Frames > 0 ? 100.0f * Left / Frames : 0.0f, RightShare = Frames > 0 ? 100.0f * Right / Frames : 0.0f;
		const float HandsShare = Frames > 0 ? 100.0f * HandsIn / Frames : 0.0f;
		AddInfo(FString::Printf(TEXT("INSPECTVIEW %s: %d frames; of the gun in the picture %.0f %% on average, %.0f %% at the least; seen from %.0f..%.0f deg (0 above, 90 its left): its left flank %.0f %% of them, its top or right %.0f %%; its middle %.0f..%.0f %% across, %.0f..%.0f %% down; both hands in the picture %.0f %%"),
			Arch, Frames, Mean, ShareLeast, SideLo, SideHi, LeftShare, RightShare, 100.0 * MidLo.X, 100.0 * MidHi.X, 100.0 * MidLo.Y, 100.0 * MidHi.Y, HandsShare));
		TestTrue(FString::Printf(TEXT("%s: the inspect is seen (%d frames)"), Arch, Frames), Frames > 40);
		// (a handgun whole; a long gun three quarters of it and more: held out in both hands and laid across the picture
		// for the first look, stood up in front of the eyes for the second, where its butt is under the picture's foot.
		// At the reload's own nearer place, as the inspect first was, a long gun showed 68 to 75 % of itself)
		const bool bShort = Rig->IsHandgun();
		const float MeanFloor = bShort ? 90.0f : 75.0f, LeastFloor = bShort ? 85.0f : 68.0f;
		TestTrue(FString::Printf(TEXT("%s: the gun is in the picture through its inspect (%.0f %% of it on average, %.0f %% at the least; %.0f and %.0f at least)"), Arch, Mean, ShareLeast,
			MeanFloor, LeastFloor), Mean >= MeanFloor && ShareLeast >= LeastFloor);
		TestTrue(FString::Printf(TEXT("%s: its left flank is turned to the eyes (%.0f %% of the inspect)"), Arch, LeftShare), LeftShare >= 20.0f);
		TestTrue(FString::Printf(TEXT("%s: and then its top and right (%.0f %% of the inspect)"), Arch, RightShare), RightShare >= 8.0f);
		TestTrue(FString::Printf(TEXT("%s: both hands are in the picture (%.0f %% of the inspect)"), Arch, HandsShare), HandsShare >= 85.0f);
		W.Run(0.6f, Face);
	}
	return true;
}

#endif
