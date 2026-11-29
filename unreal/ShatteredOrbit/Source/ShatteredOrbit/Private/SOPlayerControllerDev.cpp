// The developer's tools on the player controller: the screenshot series, the benchmark, and their share of the tick.
// None of it is in a shipping build: there every function here is an empty body (SOPlayerControllerDev.cpp is the
// only file that holds them, so that is checked in one place). The Exec functions stay declared (the header is
// read by the header tool, which knows nothing of build configurations).

#include "SOPlayerController.h"
#include "SOCombatTypes.h"
#include "SOEnemy.h"
#include "SOSpecies.h"
#include "SOCue.h"
#include "SOAreaSubsystem.h"

#include "SOLocomotionAnimInstance.h"

#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "InputMappingContext.h"
#include "EngineUtils.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "SOCharacter.h"
#include "SOGunRigComponent.h"
#include "SOViewmodelComponent.h"
#include "SOEnemy.h"
#include "SOAltered.h"
#include "SOBoss.h"
#include "Abilities/SOAbilitySet.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "Components/CapsuleComponent.h"
#include "SOOperation.h"
#include "SOOperationBarrier.h"
#include "SOEnemyAIController.h"
#include "SOLog.h"
#include "SOWeapon.h"
#include "SOInventoryComponent.h"
#include "SOJournal.h"
#include "SOLootActors.h"
#include "SOLootLibrary.h"
#include "SOExplosive.h"
#include "Misc/App.h"
#include "Containers/Ticker.h"
#include "SOGameUserSettings.h"
#include "SOFxSubsystem.h"
#include "SOWeaponData.h"
#include "SOProjectileSubsystem.h"
#include "SOHUD.h"
#include "SOTimeOfDaySubsystem.h"
#include "SOWeather.h"
#include "Engine/DirectionalLight.h"
#include "Components/LightComponent.h"
#include "SOCombatStatics.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "SOInventoryWidget.h"
#include "TimerManager.h"
#include "UnrealClient.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Engine/GameViewportClient.h"
#include "RHI.h"
#include "UnrealEngine.h"
#include "Engine/StaticMeshActor.h"
#include "Framework/Application/SlateApplication.h"
#include "Engine/CollisionProfile.h"
#include "Kismet/GameplayStatics.h"
#include "SOCharacterMovementComponent.h"
#include "SOArmBones.h"
#include "DrawDebugHelpers.h"
#include "AnimationRuntime.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"


#if UE_BUILD_SHIPPING

void ASOPlayerController::SOCaptureSeries(int32 bQuitWhenDone, int32 Set) {}
void ASOPlayerController::CaptureStep() {}
void ASOPlayerController::SOBenchmark(float Seconds, int32 bQuitWhenDone) {}
void ASOPlayerController::SOFace(const FString& Key, float Value) {}
void ASOPlayerController::SOFxStats(int32 bReset) {}
void ASOPlayerController::SOFxDensity(float Density) {}
void ASOPlayerController::FinishBenchmark() {}
void ASOPlayerController::DevTick(float DeltaTime) {}
void ASOPlayerController::DevPreTick(float DeltaTime) {}
void ASOPlayerController::DevBegin() {}

#else

void ASOPlayerController::DevBegin()
{
	// The two-player check (tools/netcheck.sh): a console command cannot be given to a machine that is still joining,
	// so each side starts its part from the command line once its own controller is in play.
	FString Side;
	if (FParse::Value(FCommandLine::Get(), TEXT("SONetCheck="), Side))
	{
		if (Side != TEXT("host") && GetNetMode() != NM_Client)
		{
			// the guest's side only means something while joined: back in a game of its own (the host has gone), it is over
			FPlatformMisc::RequestExit(false);
			return;
		}
		SOCaptureSeries(1, Side == TEXT("host") ? 21 : 22);
	}
}

void ASOPlayerController::SOCaptureSeries(int32 bQuitWhenDone, int32 Set)
{
	bCaptureQuit = bQuitWhenDone != 0;
	CaptureIndex = 0;
	CaptureWait = 0.0f;
	// Pictures only: nothing the series picks up or opens reaches the player's save.
	if (USOInventoryComponent* Inventory = SOFindInventory(this))
	{
		Inventory->bPersist = false;
	}
	// Freeze the creatures so they pose for the pictures instead of ending them.
	for (TActorIterator<ASOEnemy> It(GetWorld()); It; ++It)
	{
		if (AController* AI = It->GetController())
		{
			AI->SetActorTickEnabled(false);
			AI->StopMovement();
		}
	}

	auto Hero = [this]() { return Cast<ASOCharacter>(GetPawn()); };
	auto Shot = [this, Hero](const TCHAR* Name)
	{
		const FString File = FPaths::ProjectSavedDir() / TEXT("Screenshots") / FString::Printf(TEXT("SO_%s.png"), Name);
		FScreenshotRequest::RequestScreenshot(File, true, false); // with UI (the inventory screen is UMG)
		UE_LOG(LogShatteredOrbit, Log, TEXT("Capture: %s"), *File);
		if (ASOCharacter* H = Hero(); H && PlayerCameraManager)
		{
			UE_LOG(LogShatteredOrbit, Log, TEXT("  camera %s rot %s | actor %s yaw %.1f | aim %.2f"), *PlayerCameraManager->GetCameraLocation().ToCompactString(),
				*PlayerCameraManager->GetCameraRotation().ToCompactString(), *H->GetActorLocation().ToCompactString(), H->GetActorRotation().Yaw, H->GetAimProgress());
			if (const USOLocomotionAnimInstance* Anim = Cast<USOLocomotionAnimInstance>(H->GetMesh()->GetAnimInstance()))
			{
				const float Floor = static_cast<float>(H->GetActorLocation().Z) - H->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
				UE_LOG(LogShatteredOrbit, Log, TEXT("  body: hips %.1f cm up, pelvis drop %.1f, crouch %.2f (capsule %s, half height %.0f), lean %.1f, speed %.0f, weights idle %.2f stroll %.2f walk %.2f run %.2f jump %.2f land %.2f"),
					static_cast<float>(H->GetMesh()->GetBoneLocation(TEXT("hips")).Z) - Floor, Anim->GetPelvisDrop(), Anim->GetCrouchAlpha(), H->bIsCrouched ? TEXT("crouched") : TEXT("standing"),
					H->GetCapsuleComponent()->GetScaledCapsuleHalfHeight(), Anim->GetLeanPitch(), H->GetVelocity().Size2D(), Anim->Weights[0], Anim->Weights[8], Anim->Weights[1], Anim->Weights[2], Anim->Weights[3], Anim->Weights[9]);
			}
			const USkeletalMeshComponent* Seen = H->GetMesh();
			UE_LOG(LogShatteredOrbit, Log, TEXT("  body visible %d rendered %d head hidden %d view %d (camera %.2f out)"), Seen->IsVisible(), Seen->WasRecentlyRendered(0.2f),
				H->IsHeadHidden() ? 1 : 0, (int32)H->GetViewMode(), H->GetViewBlend());
			if (const ASOWeapon* W = H->GetWeapon())
			{
				const USkeletalMeshComponent* Bodies[1] = { H->GetMesh() };
				const USOGunRigComponent* Rigs[1] = { W->GetRig() };
				for (int32 i = 0; i < 1; ++i)
				{
					FTransform R, L;
					if (Rigs[i] && Rigs[i]->GetHandTargets(R, L))
					{
						const FVector Local = H->GetActorTransform().InverseTransformPosition(Rigs[i]->GetComponentLocation());
						UE_LOG(LogShatteredOrbit, Log, TEXT("  %s rig at %s (actor space) fwd %s | R target %s bone %s | L target %s bone %s"),
							TEXT("gun"), *Local.ToCompactString(),
							*H->GetActorTransform().InverseTransformVector(Rigs[i]->GetForwardVector()).ToCompactString(),
							*H->GetActorTransform().InverseTransformPosition(R.GetLocation()).ToCompactString(),
							*H->GetActorTransform().InverseTransformPosition(Bodies[i]->GetBoneLocation(TEXT("hand_R"))).ToCompactString(),
							*H->GetActorTransform().InverseTransformPosition(L.GetLocation()).ToCompactString(),
							*H->GetActorTransform().InverseTransformPosition(Bodies[i]->GetBoneLocation(TEXT("hand_L"))).ToCompactString());
					}
				}
			}
		}
	};
	auto Weapon = [Hero]() { ASOCharacter* H = Hero(); return H ? H->GetWeapon() : nullptr; };
	// A free camera around the character (yaw relative to the character's facing, 0 = in front looking back).
	auto Orbit = [this, Hero](float Yaw, float Distance, float Height)
	{
		ASOCharacter* H = Hero();
		if (!H)
		{
			return;
		}
		if (!CaptureCamera)
		{
			CaptureCamera = GetWorld()->SpawnActor<ACameraActor>();
		}
		const FVector Focus = H->GetActorLocation() + FVector(0, 0, 50.0f);
		const FRotator Around(0.0f, H->GetActorRotation().Yaw + Yaw, 0.0f);
		const FVector Eye = Focus + Around.Vector() * Distance + FVector(0, 0, Height);
		CaptureCamera->SetActorLocationAndRotation(Eye, (Focus - Eye).Rotation());
		SetViewTarget(CaptureCamera);
	};
	auto Look = [this](float Pitch) { SetControlRotation(FRotator(Pitch, GetControlRotation().Yaw, 0.0f)); };
	auto Do = [this](float Delay, TFunction<void()> Action, TFunction<bool()> Ready = nullptr) -> void
	{
		CaptureCues.Add({ Delay, MoveTemp(Ready), MoveTemp(Action) });
	};

	CaptureCues.Reset();
	// The first cue waits for shaders and streaming to settle.
	// A screenshot is taken at the end of the frame, so a shot cue never changes anything else.
	auto Snap = [Do, Shot](float Delay, const FString& Name, TFunction<bool()> Ready = nullptr) { Do(Delay, [Shot, Name]() { Shot(*Name); }, MoveTemp(Ready)); };
	auto Act = [Do](TFunction<void()> Action) { Do(0.05f, MoveTemp(Action)); };
	auto Fire = [Hero](bool bDown) { if (ASOCharacter* H = Hero()) { if (bDown) { H->HandleFirePressed(); } else { H->HandleFireReleased(); } } };
	auto Aim = [Hero](bool bDown) { if (ASOCharacter* H = Hero()) { if (bDown) { H->HandleAimPressed(); } else { H->HandleAimReleased(); } } };
	auto EmptyReload = [Weapon]() { if (ASOWeapon* W = Weapon()) { W->SetAmmo(0, 120); W->StartReload(); } };
	auto MidMag = [Weapon]() { const ASOWeapon* W = Weapon(); return W && W->GetPose().bSpareVisible && W->GetPose().HandAlpha > 0.5f; };
	auto MidRack = [Weapon]() { const ASOWeapon* W = Weapon(); return W && W->GetPose().Bolt > 0.06f; };
	auto View = [Hero](ESOViewMode Mode) { if (ASOCharacter* H = Hero()) { H->SetViewMode(Mode); } };

	CaptureCues.Reset();
	if (Set == 43)
	{
		// The effects' third pass (files fx3_*): the range's things that explode (a row of drums one setting off the
		// next, a wreck thrown up and left burning, a Sarketh cell's amber burst), a Sovereign rifle's gold (flash,
		// its rounds' way, where they land), a storm's rain (splashes, sheets), and the busiest moment measured: a
		// shotgun into a crowd's shields with blasts going off (FXCOST lines every half second).
		auto Explosive = [this](ESOExplosiveKind Kind, const FVector& Near) -> ASOExplosive*
		{
			ASOExplosive* Best = nullptr;
			for (TActorIterator<ASOExplosive> It(GetWorld()); It; ++It)
			{
				if (It->GetKind() == Kind && !It->IsSpent() && (!Best || FVector::DistSquared(It->GetActorLocation(), Near) < FVector::DistSquared(Best->GetActorLocation(), Near)))
				{
					Best = *It;
				}
			}
			return Best;
		};
		auto Stand = [this, Hero](const FVector& At, const FVector& Toward)
		{
			if (ASOCharacter* H = Hero())
			{
				H->SetActorLocation(At + FVector(0, 0, 100.0f));
				const FRotator Look = (Toward - (At + FVector(0, 0, 160.0f))).Rotation();
				SetControlRotation(FRotator(Look.Pitch, Look.Yaw, 0.0f));
			}
		};
		auto Watch = [this](const FVector& Eye, const FVector& At)
		{
			if (!CaptureCamera)
			{
				CaptureCamera = GetWorld()->SpawnActor<ACameraActor>();
			}
			CaptureCamera->SetActorLocationAndRotation(Eye, (At - Eye).Rotation());
			SetViewTarget(CaptureCamera);
		};
		auto Blow = [this](ASOExplosive* E) { if (E) { USOCombatStatics::ApplyDamage(GetPawn(), E, 5000.0f, false); } };
		auto Speed = [this](float Dilation) { UGameplayStatics::SetGlobalTimeDilation(this, Dilation); };
		Do(6.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			if (ASOHUD* Hud = Cast<ASOHUD>(GetHUD()))
			{
				Hud->bShowHUD = false;
			}
			View(ESOViewMode::FirstPerson);
			if (ASOCharacter* H = Hero())
			{
				H->SetCanBeDamaged(false);                       // (it stands among the blasts)
			}
			if (USOWeatherSubsystem* W = GetWorld()->GetSubsystem<USOWeatherSubsystem>())
			{
				W->bAutomatic = false;
				W->SetWeather(ESOWeather::Cloudy, 0.0f);
			}
		});
		// 1. the drums by the first spawner, from 9 m: as they stand, then one shot through and the row going up
		Act([=]() { Watch(FVector(1450, -700, 230), FVector(2330, -1085, 60)); });
		Snap(1.5f, TEXT("fx3_01_drums"));
		Act([=]() { Speed(0.35f); Blow(Explosive(ESOExplosiveKind::Drum, FVector(2300, -1150, 0))); });
		Snap(0.04f, TEXT("fx3_02_drum_blast"));
		Snap(0.12f, TEXT("fx3_03_drum_chain"));
		Snap(0.3f, TEXT("fx3_04_drum_chain_later"));
		Act([=]() { Speed(1.0f); });
		Snap(1.6f, TEXT("fx3_05_drums_after"));
		// 2. the wreck: as it stands, thrown up by its blast, down and burning
		Act([=]() { Watch(FVector(1150, 1150, 260), FVector(2000, 1850, 80)); });
		Snap(1.2f, TEXT("fx3_06_wreck"));
		Act([=]() { Speed(0.4f); Blow(Explosive(ESOExplosiveKind::Vehicle, FVector(2000, 1850, 0))); });
		Snap(0.05f, TEXT("fx3_07_wreck_blast"));
		Snap(0.2f, TEXT("fx3_08_wreck_thrown"));
		Act([=]() { Speed(1.0f); });
		Snap(2.5f, TEXT("fx3_09_wreck_burning"));
		// 3. a Sarketh cell's burst
		Act([=]() { Watch(FVector(2350, -250, 200), FVector(3040, -285, 60)); });
		Snap(1.0f, TEXT("fx3_10_cells"));
		Act([=]() { Speed(0.35f); Blow(Explosive(ESOExplosiveKind::Cell, FVector(3000, -320, 0))); });
		Snap(0.06f, TEXT("fx3_11_cell_burst"));
		Act([=]() { Speed(1.0f); });
		// 4. a Sovereign rifle firing at the far wall: first person, then from beside the line
		Do(1.0f, [=, this]()
		{
			SetViewTarget(GetPawn());
			Stand(FVector(-600, 3000, 0), FVector(4000, 3000, 260));      // (a clear line down the range to the far wall)
			if (ASOCharacter* H = Hero())
			{
				FRandomStream Rng(9);
				const USOLootTables* Tables = USOLootLibrary::GetTables();
				FSOWeaponInstance Copy = USOLootLibrary::MakeWeapon(TEXT("rifle"), Tables ? Tables->Rarities.Num() - 1 : 4, 30, Rng);
				Copy.Sight = TEXT("default");
				H->EquipInstance(Copy);
			}
		});
		Do(1.0f, [=, this]() { if (ASOCharacter* H = Hero(); H && H->GetWeapon()) { H->GetWeapon()->SetAmmo(30, 120); H->HandleFirePressed(); } });
		Do(0.18f, [=]() { Speed(0.04f); });
		Snap(0.0f, TEXT("fx3_12_sovereign_fire"));
		Act([=, this]() { Speed(1.0f); if (ASOCharacter* H = Hero()) { H->HandleFireReleased(); } });
		Act([=, this]() { Watch(FVector(1300, 2350, 190), FVector(2300, 3000, 170)); if (ASOCharacter* H = Hero(); H && H->GetWeapon()) { H->GetWeapon()->SetAmmo(30, 120); H->HandleFirePressed(); } });
		Do(0.22f, [=]() { Speed(0.04f); });
		Snap(0.0f, TEXT("fx3_13_sovereign_side"));
		Act([=, this]() { Speed(1.0f); if (ASOCharacter* H = Hero()) { H->HandleFireReleased(); } });
		// 5. a storm: the rain landing round the feet, the sheets across the range
		Do(0.5f, [=, this]()
		{
			if (USOWeatherSubsystem* W = GetWorld()->GetSubsystem<USOWeatherSubsystem>())
			{
				W->SetWeather(ESOWeather::Storm, 0.0f);
				W->SetWetness(0.9f);
			}
			SetViewTarget(GetPawn());
			Stand(FVector(-200, -2000, 0), FVector(600, -1700, 0));
		});
		Snap(6.0f, TEXT("fx3_14_rain_ground"));                        // (the eye's exposure settles into the storm)
		Act([=]() { Stand(FVector(-3200, -3200, 0), FVector(3000, 3000, 900)); });
		Snap(2.0f, TEXT("fx3_15_rain_sheets"));
		Act([=, this]() { SOFxStats(1); });
		// 6. the busiest moment: ten creatures with their shields up, a shotgun pumped into them, the drums and the
		// bottles going off among them; what it costs every half second
		Do(0.5f, [=, this]()
		{
			if (USOWeatherSubsystem* W = GetWorld()->GetSubsystem<USOWeatherSubsystem>())
			{
				W->SetWeather(ESOWeather::Cloudy, 0.0f);
			}
			Stand(FVector(1500, 0, 0), FVector(2600, 0, 100));
			FSOSpawnOptions Options;
			Options.bOnNav = false;
			for (int32 i = 0; i < 10; ++i)
			{
				if (ASOEnemy* E = USOSpeciesLibrary::Spawn(GetWorld(), TEXT("remnant"), FVector(2350 + (i % 5) * 90.0f, -260 + (i / 5) * 260.0f + (i % 2) * 40.0f, 0), 180.0f, Options))
				{
					if (AController* Brain = E->GetController())
					{
						Brain->UnPossess();
						Brain->Destroy();
					}
				}
			}
			if (ASOCharacter* H = Hero())
			{
				FRandomStream Rng(5);
				H->EquipInstance(USOLootLibrary::MakeWeapon(TEXT("shotgun"), 2, 30, Rng));
			}
		});
		for (int32 i = 0; i < 8; ++i)
		{
			Do(0.25f, [=, this]() { if (ASOCharacter* H = Hero(); H && H->GetWeapon()) { H->GetWeapon()->SetAmmo(8, 80); H->HandleFirePressed(); } });
			Do(0.25f, [=, this]()
			{
				if (ASOCharacter* H = Hero()) { H->HandleFireReleased(); }
				if (i == 2) { Blow(Explosive(ESOExplosiveKind::Cylinder, FVector(2350, 350, 0))); }
				if (i == 4) { Blow(Explosive(ESOExplosiveKind::Drum, FVector(1240, 1900, 0))); }
				SOFxStats(0);
			});
			if (i == 3)
			{
				Snap(0.0f, TEXT("fx3_16_busiest"));
			}
		}
		Do(0.5f, [=, this]() { SOFxStats(0); });
		Do(0.5f, [=, this]() { SOFxStats(0); });
		Do(0.5f, []() {});
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 44)
	{
		// Meridian Fall's things that explode where the plan put them and its storm's rain on the street (run on
		// /Game/Maps/L_Meridian; files fx3_2*): the cluster by the dead highway's road, the rain landing round the
		// feet, the street in the storm; how many the operation put down
		auto Stand = [this, Hero](const FVector& At, const FVector& Toward)
		{
			if (ASOCharacter* H = Hero())
			{
				H->SetActorLocation(At + FVector(0, 0, 100.0f));
				const FRotator Look = (Toward - (At + FVector(0, 0, 160.0f))).Rotation();
				SetControlRotation(FRotator(Look.Pitch, Look.Yaw, 0.0f));
			}
		};
		auto Floor = [this](const FVector& Over) -> FVector
		{
			FHitResult Hit;
			return GetWorld()->LineTraceSingleByChannel(Hit, Over + FVector(0, 0, 400.0f), Over - FVector(0, 0, 2000.0f), ECC_Visibility) ? FVector(Hit.ImpactPoint) : Over;
		};
		Do(16.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			if (ASOHUD* Hud = Cast<ASOHUD>(GetHUD()))
			{
				Hud->bShowHUD = false;
			}
			View(ESOViewMode::FirstPerson);
			if (ASOCharacter* H = Hero())
			{
				H->SetCanBeDamaged(false);
			}
			const ASOOperation* Op = ASOOperation::Get(this);
			UE_LOG(LogShatteredOrbit, Display, TEXT("MERIDIAN explosives put down: %d"), Op ? Op->GetNumExplosives() : -1);
			// the nearest cluster to the dead highway's road
			ASOExplosive* Best = nullptr;
			const FVector Road(-205000, -200, 0);
			for (TActorIterator<ASOExplosive> It(GetWorld()); It; ++It)
			{
				if (!Best || FVector::DistSquared2D(It->GetActorLocation(), Road) < FVector::DistSquared2D(Best->GetActorLocation(), Road))
				{
					Best = *It;
				}
			}
			if (Best)
			{
				const FVector At = Best->GetActorLocation();
				Stand(Floor(At + FVector(-850, -350, 0)), At + FVector(0, 0, 60));
				UE_LOG(LogShatteredOrbit, Display, TEXT("MERIDIAN nearest explosive at %s"), *At.ToCompactString());
			}
		});
		Snap(3.0f, TEXT("fx3_20_meridian_props"));
		Act([=, this]()
		{
			if (ASOCharacter* H = Hero())
			{
				const FVector P = H->GetActorLocation();
				SetControlRotation(FRotator(-38.0f, GetControlRotation().Yaw + 70.0f, 0.0f));
			}
		});
		Snap(2.5f, TEXT("fx3_21_meridian_rain"));
		Act([=, this]() { SetControlRotation(FRotator(2.0f, GetControlRotation().Yaw - 40.0f, 0.0f)); SOFxStats(0); });
		Snap(2.0f, TEXT("fx3_22_meridian_storm"));
		Do(0.5f, []() {});
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 41)
	{
		// The effect system on the owner's guide (files fx_*): a round's impact on each surface, the flash of each
		// kind of gun, casings in the air, the hit kinds on a body (a shield hit, a shield broken, a critical, a weak
		// point), a grenade's and a rocket's blast, the fire a rocket leaves, an energy burst. Time nearly stopped
		// for each still.
		auto Fx = [this]() { return GetWorld()->GetSubsystem<USOFxSubsystem>(); };
		auto Frame = [this](FVector& Eye, FVector& F, FVector& R, FVector& U)
		{
			FRotator Look;
			GetPlayerViewPoint(Eye, Look);
			F = Look.Vector();
			R = FRotationMatrix(Look).GetUnitAxis(EAxis::Y);
			U = FRotationMatrix(Look).GetUnitAxis(EAxis::Z);
		};
		auto Ground = [this](const FVector& Over) -> FVector
		{
			FHitResult Hit;
			return GetWorld()->LineTraceSingleByChannel(Hit, Over + FVector(0, 0, 100.0f), Over - FVector(0, 0, 600.0f), ECC_Visibility) ? FVector(Hit.ImpactPoint) : Over;
		};
		auto Slow = [this]() { UGameplayStatics::SetGlobalTimeDilation(this, 0.03f); };
		auto Normal = [this]() { UGameplayStatics::SetGlobalTimeDilation(this, 1.0f); };
		Do(6.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			if (ASOHUD* Hud = Cast<ASOHUD>(GetHUD()))
			{
				Hud->bShowHUD = false;
			}
			View(ESOViewMode::FirstPerson);
			if (ASOCharacter* H = Hero())
			{
				SetControlRotation(FRotator(-6.0f, H->GetActorRotation().Yaw + 90.0f, 0.0f));   // the open side of the range
				FRandomStream Rng(1);
				FSOWeaponInstance Copy = USOLootLibrary::MakeWeapon(TEXT("rifle"), 2, 20, Rng);   // (the rifle, whatever the profile held)
				Copy.Sight = TEXT("default");
				H->EquipInstance(Copy);
			}
		});
		// 1. a round on each surface, in a row 2.5 m ahead facing the eye: concrete, metal, dirt, wood, water, grass, flesh
		Do(0.6f, [=, this]()
		{
			USOFxSubsystem* X = Fx();
			FVector Eye, F, R, U;
			Frame(Eye, F, R, U);
			if (!X) { return; }
			const USOFxSubsystem::ESurface S[] = { USOFxSubsystem::ESurface::Concrete, USOFxSubsystem::ESurface::Metal, USOFxSubsystem::ESurface::Dirt,
				USOFxSubsystem::ESurface::Wood, USOFxSubsystem::ESurface::Water, USOFxSubsystem::ESurface::Grass };
			for (int32 i = 0; i < 6; ++i)
			{
				X->Impact(Eye + F * 250.0f + R * (i - 3.0f) * 44.0f - U * 8.0f, -F, false, FLinearColor::Black, 0.0f, false, S[i]);
			}
			X->Impact(Eye + F * 250.0f + R * 3.0f * 44.0f - U * 8.0f, -F, true, FLinearColor(0.35f, 0.04f, 0.03f), 0.0f, false);
		});
		Do(0.06f, [=]() { Slow(); });
		Snap(0.0f, TEXT("fx_01_impacts"));
		Act([=]() { Normal(); });
		Snap(0.3f, TEXT("fx_01b_impacts_later"));                 // (the dust and the bits a third of a second on)
		// 2. the flash of each kind of gun from the side: rifle, short, long, shotgun, heavy, launcher
		Do(0.8f, [=, this]()
		{
			USOFxSubsystem* X = Fx();
			FVector Eye, F, R, U;
			Frame(Eye, F, R, U);
			if (!X) { return; }
			for (int32 i = 0; i < 6; ++i)
			{
				X->MuzzleFlash(Eye + F * 200.0f + R * (i - 2.5f) * 60.0f - R * 16.0f + U * (i % 2 ? -18.0f : 18.0f), R, 1.0f, false, FLinearColor(1.0f, 0.74f, 0.4f), false,
					static_cast<USOFxSubsystem::EFlash>(i));
			}
		});
		Do(0.0f, [=]() { Slow(); });
		Snap(0.0f, TEXT("fx_02_flashes"));
		Act([=]() { Normal(); });
		// 3. casings: the rifle fired, the brass in the air to the right
		Do(0.8f, [=, this]() { if (ASOCharacter* H = Hero(); H && H->GetWeapon()) { H->GetWeapon()->SetAmmo(30, 120); H->HandleFirePressed(); } });
		Do(0.1f, [=, this]() { if (ASOCharacter* H = Hero()) { H->HandleFireReleased(); } Slow(); });
		Snap(0.0f, TEXT("fx_03_casings"));
		Act([=]() { Normal(); });
		// (and from beside the body in third person, where the brass is seen to fly and land)
		Act([=]() { View(ESOViewMode::ThirdPerson); });
		Do(0.8f, [=, this]() { if (ASOCharacter* H = Hero(); H && H->GetWeapon()) { H->HandleFirePressed(); } });
		Do(0.35f, [=, this]() { if (ASOCharacter* H = Hero()) { H->HandleFireReleased(); } Slow(); });
		Snap(0.0f, TEXT("fx_03b_casings_third"));
		Act([=]() { Normal(); View(ESOViewMode::FirstPerson); });
		// 4. the hit kinds on a body: a shield hit, a shield broken, a critical, a weak point, in a row 2 m ahead
		Do(1.0f, [=, this]()
		{
			USOFxSubsystem* X = Fx();
			FVector Eye, F, R, U;
			Frame(Eye, F, R, U);
			if (!X) { return; }
			const FVector Base = Eye + F * 200.0f - U * 4.0f;
			X->HitKind(Base - R * 75.0f, -F, true, false, false, false, FLinearColor(0.35f, 0.72f, 1.0f));
			X->HitKind(Base - R * 25.0f, -F, true, true, false, false, FLinearColor(0.35f, 0.72f, 1.0f));
			X->HitKind(Base + R * 25.0f, -F, false, false, true, false, FLinearColor(1.0f, 0.55f, 0.15f));
			X->HitKind(Base + R * 75.0f, -F, false, false, false, true, FLinearColor(1.0f, 0.85f, 0.25f));
		});
		Do(0.05f, [=]() { Slow(); });
		Snap(0.0f, TEXT("fx_04_hit_kinds"));
		Act([=]() { Normal(); });
		// 5. a grenade's blast on the ground 6 m ahead, 6. a rocket's 9 m ahead, 7. the fire it leaves, 8. an energy burst
		Do(1.5f, [=, this]()
		{
			USOFxSubsystem* X = Fx();
			FVector Eye, F, R, U;
			Frame(Eye, F, R, U);
			if (X) { X->Blast(Ground(Eye + F * 600.0f), FVector::UpVector, 150.0f, USOFxSubsystem::EBlast::Fire, FLinearColor(1.0f, 0.7f, 0.3f)); }
		});
		Do(0.1f, [=]() { Slow(); });
		Snap(0.0f, TEXT("fx_05_grenade"));
		Act([=]() { Normal(); });
		Do(2.5f, [=, this]()
		{
			USOFxSubsystem* X = Fx();
			FVector Eye, F, R, U;
			Frame(Eye, F, R, U);
			if (X) { X->Blast(Ground(Eye + F * 900.0f + R * 150.0f), FVector::UpVector, 300.0f, USOFxSubsystem::EBlast::Fire, FLinearColor(1.0f, 0.7f, 0.3f)); }
		});
		Do(0.14f, [=]() { Slow(); });
		Snap(0.0f, TEXT("fx_06_rocket"));
		Act([=]() { Normal(); });
		Do(0.35f, [=]() { Slow(); });
		Snap(0.0f, TEXT("fx_06b_rocket_later"));
		Act([=]() { Normal(); });
		Snap(1.6f, TEXT("fx_07_fire_after"));
		Do(2.5f, [=, this]()
		{
			USOFxSubsystem* X = Fx();
			FVector Eye, F, R, U;
			Frame(Eye, F, R, U);
			if (X) { X->Blast(Ground(Eye + F * 500.0f - R * 120.0f), FVector::UpVector, 150.0f, USOFxSubsystem::EBlast::Zap, FLinearColor(0.6f, 0.4f, 1.0f)); }
		});
		Do(0.05f, [=]() { Slow(); });
		Snap(0.0f, TEXT("fx_08_energy_burst"));
		Act([=]() { Normal(); });
		// 9. a hot barrel (the owner's VFX rules, 2026-11-28: "heat haze around automatic weapons", "lingering smoke
		// after sustained firing"): the rifle fired for two seconds from the eyes, seen as it fires, then as the trigger
		// is let go and the smoke leaves the muzzle; and the same from beside the body
		Do(3.0f, [=, this]() { if (ASOCharacter* H = Hero(); H && H->GetWeapon()) { H->GetWeapon()->SetAmmo(30, 120); H->HandleFirePressed(); } });
		Snap(1.9f, TEXT("fx_09_barrel_hot"));
		Do(0.1f, [=, this]() { if (ASOCharacter* H = Hero()) { H->HandleFireReleased(); } });
		Snap(0.55f, TEXT("fx_10_barrel_smoke"));
		Snap(0.7f, TEXT("fx_10b_barrel_smoke_later"));
		Act([=]() { View(ESOViewMode::ThirdPerson); });
		Do(2.5f, [=, this]() { if (ASOCharacter* H = Hero(); H && H->GetWeapon()) { H->GetWeapon()->SetAmmo(30, 120); H->HandleFirePressed(); } });
		Do(2.0f, [=, this]() { if (ASOCharacter* H = Hero()) { H->HandleFireReleased(); } });
		Snap(0.6f, TEXT("fx_11_barrel_smoke_third"));
		Act([=]() { View(ESOViewMode::FirstPerson); });
		// 10. a bolt of plasma landing two metres off, slowed: its arcs along the surface, then its secondary events
		Do(1.5f, [=, this]()
		{
			USOFxSubsystem* X = Fx();
			FVector Eye, F, R, U;
			Frame(Eye, F, R, U);
			if (X)
			{
				X->PlasmaImpact(Eye + F * 220.0f - R * 40.0f - U * 10.0f, -F, FLinearColor(0.3f, 0.8f, 1.0f), 1.6f);
				X->PlasmaImpact(Eye + F * 220.0f + R * 40.0f - U * 10.0f, -F, FLinearColor(1.0f, 0.55f, 0.15f), 1.0f);
			}
		});
		Do(0.03f, [=]() { Slow(); });
		Snap(0.0f, TEXT("fx_12_plasma_lands"));
		Act([=]() { Normal(); });
		Do(0.12f, [=]() { Slow(); });
		Snap(0.0f, TEXT("fx_12b_plasma_secondary"));
		Act([=]() { Normal(); });
		// 11. an ability's phases four metres off: its charge half way, then what it leaves
		Do(1.5f, [=, this]()
		{
			USOFxSubsystem* X = Fx();
			FVector Eye, F, R, U;
			Frame(Eye, F, R, U);
			if (X) { X->Charge(Ground(Eye + F * 400.0f) + FVector(0.0f, 0.0f, 100.0f), 150.0f, 0.9f, FLinearColor(0.3f, 0.8f, 1.0f)); }
		});
		Do(0.6f, [=]() { Slow(); });
		Snap(0.0f, TEXT("fx_13_charge"));
		Act([=]() { Normal(); });
		Do(0.4f, [=, this]()
		{
			USOFxSubsystem* X = Fx();
			FVector Eye, F, R, U;
			Frame(Eye, F, R, U);
			if (X)
			{
				X->Shockwave(Ground(Eye + F * 400.0f), 320.0f, FLinearColor(0.3f, 0.8f, 1.0f));
				X->Aftermath(Ground(Eye + F * 400.0f), 260.0f, FLinearColor(0.3f, 0.8f, 1.0f), 0.3f);
			}
		});
		Do(0.12f, [=]() { Slow(); });
		Snap(0.0f, TEXT("fx_13b_impact"));
		Act([=]() { Normal(); });
		Snap(1.2f, TEXT("fx_13c_aftermath"));
		Do(0.5f, []() {});
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 40)
	{
		// The third-person hold through the aim's pitch (files hp_<pitch>_<view>; the owner, 2026-11-20: "when looking
		// down completely and in third person the players hand splits and the gun moves weirdly"): the body at rest
		// and aiming, the view pitched from straight down to high up, from a camera ahead and to the right of the body
		// (both hands and the gun in the picture) and from beside it; the fit's report (HOLDFIT) at each.
		// -SOGuns=<archetype> (the rifle by default).
		FString Arch = TEXT("rifle");
		FParse::Value(FCommandLine::Get(), TEXT("SOGuns="), Arch, false);
		auto Cam = [this, Hero](int32 Which)
		{
			ASOCharacter* H = Hero();
			if (Which < 0 || !H)
			{
				SetViewTarget(H);
				return;
			}
			if (!CaptureCamera)
			{
				CaptureCamera = GetWorld()->SpawnActor<ACameraActor>();
			}
			// (attached afresh each time: moved while attached, the camera stayed where its first view put it)
			CaptureCamera->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
			CaptureCamera->AttachToActor(H, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
			// 0 ahead and to the right, 1 beside, 2 close on the face from below (a view pitched down), 3 from above (up);
			// the face from the support side: from the right the gun is in front of it
			const FVector Rel = Which == 0 ? FVector(230.0f, 150.0f, 30.0f) : Which == 1 ? FVector(60.0f, 260.0f, 40.0f)
				: Which == 2 ? FVector(65.0f, -45.0f, 10.0f) : FVector(50.0f, -60.0f, 118.0f);
			const FVector Look = Which >= 2 ? FVector(0.0f, 0.0f, 68.0f) : FVector(20.0f, 0.0f, 30.0f);
			CaptureCamera->SetActorRelativeLocation(Rel);
			CaptureCamera->SetActorRelativeRotation((Look - Rel).Rotation());
			SetViewTarget(CaptureCamera);
		};
		auto Report = [this, Hero](const FString& Label)
		{
			ASOCharacter* H = Hero();
			const ASOWeapon* W = H ? H->GetWeapon() : nullptr;
			const USOGunRigComponent* Rig = W ? W->GetRig() : nullptr;
			if (Rig && H->GetMesh())
			{
				const USOLocomotionAnimInstance::FHoldReport R = USOLocomotionAnimInstance::MeasureHold(Rig, H->GetMesh());
				UE_LOG(LogShatteredOrbit, Display, TEXT("HOLDPITCH %s: %s"), *Label, *R.ToString());
				const float* Sw = USOLocomotionAnimInstance::DebugSwing[0];
				UE_LOG(LogShatteredOrbit, Display, TEXT("HOLDSWING %s: firing elbow pole %.2f straight %.2f taken %.2f ask %.2f most %.2f"), *Label, Sw[0], Sw[1], Sw[2], Sw[3], Sw[4]);
			}
		};
		Do(6.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			if (ASOHUD* Hud = Cast<ASOHUD>(GetHUD()))
			{
				Hud->bShowHUD = false;
			}
			View(ESOViewMode::ThirdPerson);
			if (ASOCharacter* H = Hero())
			{
				FRandomStream Rng(FCrc::StrCrc32(*Arch));
				FSOWeaponInstance Wi = USOLootLibrary::MakeWeapon(FName(*Arch), 2, 20, Rng);
				Wi.Sight = TEXT("default");
				H->EquipInstance(Wi);
			}
		});
		const float Pitches[] = { -89.0f, -70.0f, -45.0f, 0.0f, 45.0f, 75.0f };
		for (int32 Pass = 0; Pass < 2; ++Pass)                  // at rest, then aiming
		{
			for (float P : Pitches)
			{
				const FString Tag = FString::Printf(TEXT("%s%d"), Pass ? TEXT("aim_") : TEXT(""), FMath::RoundToInt(P));
				Act([=, this]() { Look(P); Aim(Pass == 1); Cam(0); });
				Snap(0.7f, *FString::Printf(TEXT("hp_%s_front"), *Tag));
				Act([=, this]() { Cam(1); });
				Snap(0.15f, *FString::Printf(TEXT("hp_%s_side"), *Tag), [=, this]() { Report(Tag); return true; });
				Act([=, this]() { Cam(P < 0.0f ? 2 : 3); });          // close on the face: the eyes in their sockets
				Snap(0.15f, *FString::Printf(TEXT("hp_%s_face"), *Tag));
			}
		}
		// On the sights looking down and turning counter-clockwise (the owner, 2026-11-23: "when scoping in third person and
		// looking down and moving counter clockwise the right arm is basically gone and moved into the body"): from the
		// player's own shoulder camera, ahead and beside, half a second into a turn to the left (files hp_turn_<pitch>_*)
		for (const float P : { -45.0f, -70.0f })
		{
			const FString Tag = FString::Printf(TEXT("turn_%d"), FMath::RoundToInt(P));
			Act([=, this]() { Look(P); Aim(true); Cam(-1); CaptureTurn = -90.0f; });
			Snap(0.6f, *FString::Printf(TEXT("hp_%s_cam"), *Tag), [=, this]() { Report(Tag); return true; });
			Act([=, this]() { Cam(0); });
			Snap(0.1f, *FString::Printf(TEXT("hp_%s_front"), *Tag));
			Act([=, this]() { Cam(1); });
			Snap(0.1f, *FString::Printf(TEXT("hp_%s_side"), *Tag));
			Act([=, this]() { CaptureTurn = 0.0f; Aim(false); Look(0.0f); Cam(-1); });
			Do(0.6f, []() {});
		}
		Act([=, this]() { Aim(false); Look(0.0f); Cam(-1); CaptureTurn = 0.0f; });
		Do(0.5f, []() {});
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 39)
	{
		// The movement flow (files mv_*): the guide's sprint, slide, dodge, jump, landing and strafe from the eye (the
		// field of view, the lean, the roll, the dip), then the slide and the dodge from a camera beside the body.
		auto Dilate = [this](float Rate) { UGameplayStatics::SetGlobalTimeDilation(this, Rate); };
		TSharedRef<FTransform> Start = MakeShared<FTransform>();
		auto Reset = [this, Hero, Start]()
		{
			if (ASOCharacter* H = Hero())
			{
				H->TeleportTo(Start->GetLocation(), Start->Rotator());
				H->GetCharacterMovement()->StopMovementImmediately();
				H->HandleSprintReleased();
				H->UnCrouch();
			}
			CaptureMove = FVector2D::ZeroVector;
		};
		auto Beside = [this, Hero](bool bOn)
		{
			ASOCharacter* H = Hero();
			if (!bOn || !H)
			{
				SetViewTarget(H);
				return;
			}
			if (!CaptureCamera)
			{
				CaptureCamera = GetWorld()->SpawnActor<ACameraActor>();
			}
			CaptureCamera->AttachToActor(H, FAttachmentTransformRules::KeepRelativeTransform);
			const FVector Rel(120.0f, 300.0f, 60.0f), Look(60.0f, 0.0f, 20.0f);    // (on the right: the dodge goes left, away)
			CaptureCamera->SetActorRelativeLocation(Rel);
			CaptureCamera->SetActorRelativeRotation((Look - Rel).Rotation());
			SetViewTarget(CaptureCamera);
		};
		auto InState = [Hero](ESOMovementState S) { return [Hero, S]() { const ASOCharacter* H = Hero(); const USOCharacterMovementComponent* M = H ? H->GetSOMovement() : nullptr; return M && M->GetMovementState() == S; }; };
		Do(6.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			Look(0.0f);
			SetControlRotation(GetControlRotation() + FRotator(0.0f, 180.0f, 0.0f));
			if (ASOCharacter* H = Hero())
			{
				*Start = H->GetActorTransform();
			}
			View(ESOViewMode::FirstPerson);
		});
		Snap(0.5f, TEXT("mv_0_idle"));
		// sprint: the view widens and leans forward
		Act([=, this]() { if (ASOCharacter* H = Hero()) { H->HandleSprintPressed(); } CaptureMove = FVector2D(0.0f, 1.0f); });
		Snap(1.3f, TEXT("mv_1_sprint"));
		// slide out of the sprint: low, rolled, wide
		Act([=, this]() { if (ASOCharacter* H = Hero()) { H->HandleCrouchPressed(); } });
		Snap(0.0f, TEXT("mv_2_slide"), InState(ESOMovementState::Slide));
		Snap(0.3f, TEXT("mv_2_slide_b"));
		Act([=, this]() { if (ASOCharacter* H = Hero()) { H->HandleCrouchReleased(); H->HandleCrouchPressed(); H->HandleCrouchReleased(); } Reset(); });
		// a dodge to the left (away from the pillar the range starts beside: into it the gun went into the wall):
		// the view rolls into it, the gun trails
		// (first six metres back from the pillar the range starts beside: against a wall the gun went into it)
		Do(0.3f, [=, this]() { CaptureMove = FVector2D(0.0f, -1.0f); });
		Do(1.6f, [=, this]() { CaptureMove = FVector2D(-1.0f, 0.0f); });
		Act([=, this]() { if (ASOCharacter* H = Hero()) { H->HandleDodgePressed(); } Dilate(0.1f); });   // (0.22 s: slowed to catch it)
		Snap(0.0f, TEXT("mv_3_dodge"), InState(ESOMovementState::Dodge));
		Snap(0.008f, TEXT("mv_3_dodge_b"), [=, this]()
		{
			// (what the picture shows: the dodge's state, the gun and the arms, the eye)
			if (ASOCharacter* H = Hero())
			{
				const USOCharacterMovementComponent* M = H->GetSOMovement();
				const ASOWeapon* W = H->GetWeapon();
				const USOGunRigComponent* R = W ? W->GetRig() : nullptr;
				const FVector Eye = H->GetEyeTransform(true).GetLocation();
				UE_LOG(LogShatteredOrbit, Display, TEXT("MVDODGE state=%d mode=%d custom=%d vel=%s arms vis=%d at=%s rig=%s shown=%d fov=%.1f eye=%s stowed=%d fists=%d"),
					M ? static_cast<int32>(M->GetMovementState()) : -1, M ? static_cast<int32>(M->MovementMode.GetValue()) : -1, M ? M->CustomMovementMode : -1,
					*H->GetVelocity().ToString(), H->GetMesh() ? H->GetMesh()->IsVisible() : -1,
					H->GetMesh() ? *H->GetMesh()->GetComponentLocation().ToString() : TEXT("-"),
					R ? *R->GetComponentLocation().ToString() : TEXT("-"), R ? R->IsVisible() : -1,
					H->GetCamera() ? H->GetCamera()->FieldOfView : -1.0f, *Eye.ToString(), H->IsWeaponStowed(), H->IsFists());
			}
			return true;
		});
		Snap(0.008f, TEXT("mv_3_dodge_c"));
		Act([=, this]() { Dilate(1.0f); Reset(); });
		// a jump and its landing: the dip (in the open, six metres back)
		Do(0.3f, [=, this]() { CaptureMove = FVector2D(0.0f, -1.0f); });
		Do(1.6f, [=, this]() { CaptureMove = FVector2D::ZeroVector; if (ASOCharacter* H = Hero()) { H->HandleJumpPressed(); } });
		Snap(0.0f, TEXT("mv_4_jump"), InState(ESOMovementState::Jump));
		Act([=, this]() { if (ASOCharacter* H = Hero()) { H->HandleJumpReleased(); } });
		Snap(0.0f, TEXT("mv_5_land"), InState(ESOMovementState::Land));
		// a strafe: the lean
		Do(0.8f, [=, this]() { CaptureMove = FVector2D(-1.0f, 0.0f); });
		Snap(0.5f, TEXT("mv_6_strafe"));
		Act([=, this]() { Reset(); });
		// the body from beside it: the slide, the dodge
		Do(0.5f, [=, this]() { View(ESOViewMode::ThirdPerson); Beside(true); });
		Act([=, this]() { if (ASOCharacter* H = Hero()) { H->HandleSprintPressed(); } CaptureMove = FVector2D(0.0f, 1.0f); });
		Do(1.2f, [=, this]() { if (ASOCharacter* H = Hero()) { H->HandleCrouchPressed(); } });
		Snap(0.0f, TEXT("mv_t_slide"), InState(ESOMovementState::Slide));
		Snap(0.25f, TEXT("mv_t_slide_b"));
		Act([=, this]() { if (ASOCharacter* H = Hero()) { H->HandleCrouchReleased(); H->HandleCrouchPressed(); H->HandleCrouchReleased(); } Reset(); });
		Do(0.3f, [=, this]() { CaptureMove = FVector2D(0.0f, -1.0f); });
		Do(1.6f, [=, this]() { CaptureMove = FVector2D(-1.0f, 0.0f); });
		Act([=, this]() { if (ASOCharacter* H = Hero()) { H->HandleDodgePressed(); } Dilate(0.1f); });
		Snap(0.0f, TEXT("mv_t_dodge"), InState(ESOMovementState::Dodge));
		Snap(0.008f, TEXT("mv_t_dodge_b"));
		Snap(0.008f, TEXT("mv_t_dodge_c"));
		Act([=, this]() { Dilate(1.0f); Reset(); Beside(false); });
		Do(0.5f, []() {});
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 38)
	{
		CaptureHud();   // the HUD in play (SOPlayerControllerHudDev.cpp)
		return;
	}
	if (Set == 47)
	{
		// The third-person combat stance (files st_<gun>_<state>_<view>): each gun in the hands, the body turned to the
		// sun, at rest then aiming, seen from in front, from the support side, from the side and from behind; one
		// exposure, no HUD, the profile not saved meanwhile. -SOGuns=<archetype>[,...] (one of each class by default),
		// -SOStanceViews=0,90,180,270.
		FString List = TEXT("smg,rifle,hmg,sniper,shotgun,pistol,rocket");
		FParse::Value(FCommandLine::Get(), TEXT("SOGuns="), List, false);
		FString ViewList = TEXT("20,90,180,270");
		FParse::Value(FCommandLine::Get(), TEXT("SOStanceViews="), ViewList, false);
		const FString Pre = TEXT("st");
		TArray<FString> Guns, ViewStr;
		List.ParseIntoArray(Guns, TEXT(","));
		ViewList.ParseIntoArray(ViewStr, TEXT(","));
		auto Body = [this, Hero](float Yaw)
		{
			ASOCharacter* H = Hero();
			if (!H || !H->GetMesh())
			{
				return;
			}
			if (!CaptureCamera)
			{
				CaptureCamera = GetWorld()->SpawnActor<ACameraActor>();
			}
			const FVector Focus = H->GetMesh()->GetBoneLocation(TEXT("hips")) + FVector(0.0f, 0.0f, 12.0f);
			const FRotator Around(0.0f, H->GetActorRotation().Yaw + Yaw, 0.0f);
			const FVector Eye = Focus + Around.Vector() * 400.0f + FVector(0.0f, 0.0f, 25.0f);
			CaptureCamera->SetActorLocationAndRotation(Eye, (Focus - Eye).Rotation());
			if (ACameraActor* Cam = Cast<ACameraActor>(CaptureCamera))
			{
				UCameraComponent* C = Cam->GetCameraComponent();
				C->SetFieldOfView(40.0f);
				C->SetConstraintAspectRatio(false);
				float EV = 2.2f;
				FParse::Value(FCommandLine::Get(), TEXT("-SOOutfitEV="), EV);
				C->PostProcessSettings.bOverride_AutoExposureMinBrightness = true;
				C->PostProcessSettings.bOverride_AutoExposureMaxBrightness = true;
				C->PostProcessSettings.AutoExposureMinBrightness = EV;
				C->PostProcessSettings.AutoExposureMaxBrightness = EV;
				C->PostProcessBlendWeight = 1.0f;
			}
			SetViewTarget(CaptureCamera);
		};
		auto FaceSun = [this, Hero]()
		{
			ASOCharacter* H = Hero();
			for (TActorIterator<ADirectionalLight> It(GetWorld()); H && It; ++It)
			{
				FVector ToSun = -It->GetActorForwardVector();
				ToSun.Z = 0.0f;
				if (ToSun.Normalize())
				{
					const FRotator Face(0.0f, ToSun.Rotation().Yaw - 20.0f, 0.0f);
					SetControlRotation(Face);
					H->SetActorRotation(Face);
				}
				break;
			}
		};
		// (what the picture shows, measured: in the actor's frame, cm, X forward, Y right, Z up)
		auto Geo = [this, Hero](const FString& Label)
		{
			const ASOCharacter* H = Hero();
			const USkeletalMeshComponent* M = H ? H->GetMesh() : nullptr;
			if (!M)
			{
				return true;
			}
			const FTransform A = H->GetActorTransform();
			auto At = [&](const TCHAR* Bone) { return M->GetBoneIndex(Bone) == INDEX_NONE ? FVector::ZeroVector : A.InverseTransformPosition(M->GetBoneLocation(Bone)); };
			auto Str = [](const FVector& V) { return FString::Printf(TEXT("(%.0f %.0f %.0f)"), V.X, V.Y, V.Z); };
			FString Out = FString::Printf(TEXT("STANCEGEO %s ready %.2f:"), *Label, H->GetCombatReady());
			for (const TCHAR* Bone : { TEXT("upperarm_R"), TEXT("forearm_R"), TEXT("hand_R"), TEXT("upperarm_L"), TEXT("forearm_L"), TEXT("hand_L"),
				TEXT("hips"), TEXT("thigh_L"), TEXT("shin_L"), TEXT("foot_L"), TEXT("thigh_R"), TEXT("shin_R"), TEXT("foot_R"), TEXT("head") })
			{
				Out += FString::Printf(TEXT(" %s %s"), Bone, *Str(At(Bone)));
			}
			const ASOWeapon* W = H->GetWeapon();
			if (const USOGunRigComponent* Rig = W ? W->GetRig() : nullptr; Rig && Rig->IsBuilt())
			{
				const FBox B = Rig->GetRigBounds();
				const FTransform R = Rig->GetComponentTransform();
				Out += FString::Printf(TEXT(" butt %s muzzle %s"), *Str(A.InverseTransformPosition(R.TransformPosition(FVector(B.Min.X, 0.0f, 1.5f)))),
					*Str(A.InverseTransformPosition(R.TransformPosition(FVector(B.Max.X, 0.0f, 0.0f)))));
				const USOLocomotionAnimInstance::FHoldReport Rep = USOLocomotionAnimInstance::MeasureHold(Rig, M);
				Out += FString::Printf(TEXT(" wrist %.0f/%.0f inside %d/%d [%s|%s] palm %.1f/%.1f"), Rep.WristBend[0], Rep.WristBend[1], Rep.Inside[0], Rep.Inside[1], *Rep.Which[0], *Rep.Which[1],
					Rep.PalmGap[0], Rep.PalmGap[1]);
			}
			const float* S0 = USOLocomotionAnimInstance::DebugSwing[0];
			const float* S1 = USOLocomotionAnimInstance::DebugSwing[1];
			Out += FString::Printf(TEXT(" swingR %.2f/%.2f/%.2f swingL %.2f/%.2f/%.2f"), S0[0], S0[1], S0[2], S1[0], S1[1], S1[2]);
			UE_LOG(LogShatteredOrbit, Display, TEXT("%s"), *Out);
			return true;
		};
		// the player's own third-person camera (behind, over the right shoulder: what the owner looks at)
		auto Own = [this, Hero]()
		{
			if (ASOCharacter* H = Hero())
			{
				SetViewTarget(H);
			}
		};
		Do(6.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			if (USOInventoryComponent* Inv = SOFindInventory(this))
			{
				Inv->bPersist = false;
			}
			View(ESOViewMode::ThirdPerson);
			if (ASOHUD* Hud = Cast<ASOHUD>(GetHUD()))
			{
				Hud->bShowHUD = false;
			}
			FaceSun();
		});
		for (const FString& Gun : Guns)
		{
			Act([=, this]()
			{
				if (ASOCharacter* H = Hero())
				{
					FRandomStream Rng(FCrc::StrCrc32(*Gun));
					FSOWeaponInstance W = USOLootLibrary::MakeWeapon(FName(*Gun), 2, 20, Rng);
					W.Sight = TEXT("default");
					H->EquipInstance(W);
				}
				FaceSun();
			});
			Do(1.2f, []() {});
			// relaxed (as equipped: nothing has happened), at the ready (a fight going on), on the sights
			for (int32 State = 0; State < 3; ++State)
			{
				if (State == 1)
				{
					Act([=, this]() { if (ASOCharacter* H = Hero()) { H->MarkCombat(); } FaceSun(); });
					Do(0.8f, [=, this]() { if (ASOCharacter* H = Hero()) { H->MarkCombat(); } });
				}
				if (State == 2)
				{
					Act([=, this]() { if (ASOCharacter* H = Hero()) { H->HandleAimPressed(); } FaceSun(); });
					Do(0.8f, []() {});
				}
				static const TCHAR* StanceStates[] = { TEXT("relaxed"), TEXT("ready"), TEXT("aim") };
				for (const FString& V : ViewStr)
				{
					const float Yaw = FCString::Atof(*V);
					Act([=, this]() { FaceSun(); Body(Yaw); if (State == 1) { if (ASOCharacter* H = Hero()) { H->MarkCombat(); } } });
					const FString Name = FString::Printf(TEXT("%s_%s_%s_%d"), *Pre, *Gun, StanceStates[State], int32(Yaw));
					Snap(0.6f, Name, [=]() { return Geo(Name); });
				}
				Act([=, this]() { Own(); if (State == 1) { if (ASOCharacter* H = Hero()) { H->MarkCombat(); } } });
				Snap(0.6f, FString::Printf(TEXT("%s_%s_%s_cam"), *Pre, *Gun, StanceStates[State]));
				if (State == 2)
				{
					Act([=, this]() { if (ASOCharacter* H = Hero()) { H->HandleAimReleased(); } });
				}
			}
			// What the owner did: at the ready the view turned on the spot (the feet stay planted under it), then on the
			// sights and off them again ("if you zoom in then zoom out the player legs are completely wrong and crossed")
			Act([=, this]()
			{
				if (ASOCharacter* H = Hero())
				{
					H->MarkCombat();
				}
				SetControlRotation(GetControlRotation() + FRotator(0.0f, 30.0f, 0.0f));
				Own();
			});
			Snap(0.6f, FString::Printf(TEXT("%s_%s_turned_cam"), *Pre, *Gun), [=]() { return Geo(FString::Printf(TEXT("%s_%s_turned"), *Pre, *Gun)); });
			Act([=, this]() { if (ASOCharacter* H = Hero()) { H->HandleAimPressed(); } SetControlRotation(GetControlRotation() + FRotator(0.0f, -55.0f, 0.0f)); });
			Do(1.0f, [=, this]() { if (ASOCharacter* H = Hero()) { H->HandleAimReleased(); } });
			Snap(0.7f, FString::Printf(TEXT("%s_%s_after_cam"), *Pre, *Gun), [=]() { return Geo(FString::Printf(TEXT("%s_%s_after"), *Pre, *Gun)); });
			for (const float Yaw : { 0.0f, 180.0f })
			{
				Act([=, this]() { Body(Yaw); });
				Snap(0.3f, FString::Printf(TEXT("%s_%s_after_%d"), *Pre, *Gun, int32(Yaw)));
			}
			// (the next gun starts relaxed again: nothing has happened with it)
			Act([=, this]() { if (ASOCharacter* H = Hero()) { H->CancelCombat(); } FaceSun(); });
			Do(1.0f, []() {});
		}
		Do(0.5f, []() {});
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 51)
	{
		// One shot, slowed nearly to a stop, from the player's own eyes at the hip and on the sights (the owner,
		// 2026-11-23: "when shot there are 2 particle effects"; files fs_<gun>_<hip|aim>_<n>): what a shot draws and where.
		FString List = TEXT("sidearm,rifle");
		FParse::Value(FCommandLine::Get(), TEXT("SOGuns="), List, false);
		TArray<FString> Guns;
		List.ParseIntoArray(Guns, TEXT(","));
		Do(6.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			if (USOInventoryComponent* Inv = SOFindInventory(this))
			{
				Inv->bPersist = false;
			}
			View(ESOViewMode::FirstPerson);
			SetViewTarget(Hero());
		});
		for (const FString& Gun : Guns)
		{
			for (int32 Pass = 0; Pass < 2; ++Pass)
			{
				const TCHAR* Where = Pass == 0 ? TEXT("hip") : TEXT("aim");
				Act([=, this]()
				{
					if (ASOCharacter* H = Hero())
					{
						FRandomStream Rng(FCrc::StrCrc32(*Gun));
						FSOWeaponInstance Wi = USOLootLibrary::MakeWeapon(FName(*Gun), 2, 20, Rng);
						Wi.Sight = TEXT("reflex");
						H->EquipInstance(Wi);
						H->MarkCombat();
					}
					if (Pass == 1)
					{
						Aim(true);
					}
				});
				Do(1.5f, [=, this]() { if (ASOCharacter* H = Hero()) { H->MarkCombat(); } ConsoleCommand(TEXT("slomo 0.04")); });
				Act([=, this]() { Fire(true); });
				for (int32 f = 0; f < 8; ++f)
				{
					Snap(f == 0 ? 0.0f : 0.004f, FString::Printf(TEXT("fs_%s_%s_%d"), *Gun, Where, f));
				}
				Act([=, this]() { Fire(false); ConsoleCommand(TEXT("slomo 1")); Aim(false); });
				Do(1.0f, []() {});
			}
		}
		Do(0.5f, []() {});
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 50)
	{
		// The camera, frame by frame, in every state a player is in (the owner, 2026-11-23: "the screen shakes again since
		// we moved the camera again, this fix should be automated because what if we have a fov slider"): at the game's own
		// frame rate, standing and walking, relaxed, at the ready and on the sights, turning; SHAKE lines: the camera's
		// place against the body (second differences, and how often its motion turns back on itself: a shake turns back
		// every frame or two, a sway seldom), its turn, the gun against the camera. -SOGuns=<archetype>[,...];
		// -SOEyeDrop=<cm> moves the camera on the head for the run; -SOFov=<deg> sets the field of view.
		FString List = TEXT("rifle,sidearm");
		FParse::Value(FCommandLine::Get(), TEXT("SOGuns="), List, false);
		TArray<FString> Guns;
		List.ParseIntoArray(Guns, TEXT(","));
		float Drop = 0.0f, Fov = 0.0f, MaxFps = 0.0f;
		FParse::Value(FCommandLine::Get(), TEXT("SOEyeDrop="), Drop);
		FParse::Value(FCommandLine::Get(), TEXT("SOFov="), Fov);
		FParse::Value(FCommandLine::Get(), TEXT("SOMaxFps="), MaxFps);
		struct FProbe
		{
			bool bOn = false;
			float Jitter = 0.0f;
			float Sweep = 0.0f, SweepTime = 0.0f;     // (looking down and up: degrees down at most, over two seconds)
			FRandomStream Hand = FRandomStream(7);
			FString Label;
			TArray<FVector> Cam, Gun, ElbowL, ElbowR;
			TArray<FQuat> Rot;
			TArray<float> Dt;
			FTSTicker::FDelegateHandle Handle;
		};
		TSharedRef<FProbe> Probe = MakeShared<FProbe>();
		TSharedRef<FVector> Home = MakeShared<FVector>(FVector::ZeroVector);
		TWeakObjectPtr<ASOPlayerController> Self(this);
		Probe->Handle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Probe, Self](float Dt)
		{
			ASOPlayerController* PC = Self.Get();
			const ASOCharacter* H = PC ? Cast<ASOCharacter>(PC->GetPawn()) : nullptr;
			if (PC && Probe->Jitter > 0.0f)
			{
				// (a hand on a mouse: small turns every frame, this way and that)
				PC->SetControlRotation(PC->GetControlRotation() + FRotator(Probe->Hand.FRandRange(-Probe->Jitter, Probe->Jitter), Probe->Hand.FRandRange(-Probe->Jitter, Probe->Jitter), 0.0f));
			}
			if (PC && Probe->Sweep > 0.0f)
			{
				// (looking down and back up, eased, over two seconds)
				Probe->SweepTime += Dt;
				const float Pitch = -Probe->Sweep * 0.5f * (1.0f - FMath::Cos(2.0f * PI * Probe->SweepTime / 2.0f));
				PC->SetControlRotation(FRotator(Pitch, PC->GetControlRotation().Yaw, 0.0f));
			}
			if (!Probe->bOn || !H || !PC->PlayerCameraManager)
			{
				return true;
			}
			const FMinimalViewInfo& V = PC->PlayerCameraManager->GetCameraCacheView();
			const FTransform Cam(V.Rotation, V.Location);
			Probe->Cam.Add(H->GetActorTransform().InverseTransformPosition(V.Location));
			Probe->Rot.Add(V.Rotation.Quaternion());
			Probe->Gun.Add(H->GetViewmodel() ? Cam.InverseTransformPosition(H->GetViewmodel()->GetComponentLocation()) : FVector::ZeroVector);
			// (the elbows on the body, the actor's frame: the forearm's root)
			const USkeletalMeshComponent* Body = H->GetMesh();
			Probe->ElbowL.Add(Body ? H->GetActorTransform().InverseTransformPosition(Body->GetBoneLocation(TEXT("forearm_L"))) : FVector::ZeroVector);
			Probe->ElbowR.Add(Body ? H->GetActorTransform().InverseTransformPosition(Body->GetBoneLocation(TEXT("forearm_R"))) : FVector::ZeroVector);
			Probe->Dt.Add(Dt);
			FString TraceOf;
			if (FParse::Value(FCommandLine::Get(), TEXT("SOTrace="), TraceOf) && Probe->Label.Contains(TraceOf) && Body)
			{
				// (one phase frame by frame: the camera and the head on the body, the hips, how the body moves)
				const FVector Hd = H->GetActorTransform().InverseTransformPosition(Body->GetBoneLocation(TEXT("head")));
				const FVector Hp = H->GetActorTransform().InverseTransformPosition(Body->GetBoneLocation(TEXT("hips")));
				const USOCharacterMovementComponent* Mv = H->GetSOMovement();
				UE_LOG(LogShatteredOrbit, Display, TEXT("TRACE %s %d: camera %.1f %.1f %.1f head %.1f %.1f %.1f hips %.1f %.1f %.1f; speed %.0f, state %d, crouched %d, sprinting %d, dt %.1f ms"),
					*Probe->Label, Probe->Cam.Num(), Probe->Cam.Last().X, Probe->Cam.Last().Y, Probe->Cam.Last().Z, Hd.X, Hd.Y, Hd.Z, Hp.X, Hp.Y, Hp.Z,
					H->GetVelocity().Size2D(), Mv ? static_cast<int32>(Mv->GetMovementState()) : -1, H->bIsCrouched ? 1 : 0, Mv && Mv->IsSprinting() ? 1 : 0, 1000.0f * Dt);
			}
			FString ElbowOf = TEXT("ready walking");        // (-SOElbowTrace, or -SOElbowTrace=<part of a phase's name>)
			const bool bElbowTrace = FParse::Param(FCommandLine::Get(), TEXT("SOElbowTrace")) || FParse::Value(FCommandLine::Get(), TEXT("SOElbowTrace="), ElbowOf);
			if (bElbowTrace && Probe->Label.Contains(ElbowOf) && Body && Probe->ElbowR.Num() % 2 == 0)
			{
				// (the firing elbow frame by frame: where it is on the body, the swing the hold pass asked for, and the hand
				// and the shoulder it hangs between)
				const float* Sw = USOLocomotionAnimInstance::DebugSwing[0];
				const FVector Sh = H->GetActorTransform().InverseTransformPosition(Body->GetBoneLocation(TEXT("upperarm_R")));
				const FVector Hd = H->GetActorTransform().InverseTransformPosition(Body->GetBoneLocation(TEXT("hand_R")));
				const FVector& El = Probe->ElbowR.Last();
				UE_LOG(LogShatteredOrbit, Display, TEXT("ELBOWTRACE %s %d: elbow %.1f %.1f %.1f shoulder %.1f %.1f %.1f hand %.1f %.1f %.1f; swing asked %.2f straight %.2f taken %.2f ask %.2f; trunk clear %.2f wrist %.1f swing %.2f (%.0f)"),
					*Probe->Label, Probe->ElbowR.Num(), El.X, El.Y, El.Z, Sh.X, Sh.Y, Sh.Z, Hd.X, Hd.Y, Hd.Z, Sw[0], Sw[1], Sw[2], Sw[3], Sw[5], Sw[6], Sw[7], Sw[8]);
			}
			return true;
		}));
		auto Start = [Probe](const FString& Label) { Probe->Label = Label; Probe->Cam.Reset(); Probe->Gun.Reset(); Probe->ElbowL.Reset(); Probe->ElbowR.Reset(); Probe->Rot.Reset(); Probe->Dt.Reset(); Probe->bOn = true; };
		auto Stop = [Probe]()
		{
			Probe->bOn = false;
			const TArray<FVector>& C = Probe->Cam;
			const int32 N = C.Num();
			if (N < 4)
			{
				return;
			}
			float Jerk = 0.0f, JerkSum = 0.0f, GunJerk = 0.0f, RotJerk = 0.0f, DtMax = 0.0f, DtSum = 0.0f;
			int32 Flips = 0, Steps = 0;
			for (int32 i = 0; i < N; ++i)
			{
				DtMax = FMath::Max(DtMax, Probe->Dt[i]);
				DtSum += Probe->Dt[i];
				if (i < 2)
				{
					continue;
				}
				const float J = static_cast<float>((C[i] - 2.0 * C[i - 1] + C[i - 2]).Size());
				Jerk = FMath::Max(Jerk, J);
				JerkSum += J * J;
				GunJerk = FMath::Max(GunJerk, static_cast<float>((Probe->Gun[i] - 2.0 * Probe->Gun[i - 1] + Probe->Gun[i - 2]).Size()));
				const FQuat D1 = Probe->Rot[i] * Probe->Rot[i - 1].Inverse(), D0 = Probe->Rot[i - 1] * Probe->Rot[i - 2].Inverse();
				RotJerk = FMath::Max(RotJerk, FMath::RadiansToDegrees(static_cast<float>((D1 * D0.Inverse()).GetAngle())));
				// (the motion turning back on itself: up and down, side to side, along the body)
				const FVector A = C[i] - C[i - 1], B = C[i - 1] - C[i - 2];
				for (int32 k = 0; k < 3; ++k)
				{
					if (FMath::Abs(A[k]) > 0.02 && FMath::Abs(B[k]) > 0.02)
					{
						++Steps;
						Flips += A[k] * B[k] < 0.0 ? 1 : 0;
					}
				}
			}
			FBox Box(ForceInit);
			for (const FVector& P : C)
			{
				Box += P;
			}
			UE_LOG(LogShatteredOrbit, Display, TEXT("SHAKE %s: %d frames, %.1f ms (at worst %.1f); the camera on the body sways %.2f x %.2f x %.2f cm, jerks %.3f cm a frame at worst (%.3f rms), turns back %d of %d steps; its turn jerks %.3f deg; the gun against it jerks %.3f cm"),
				*Probe->Label, N, 1000.0f * DtSum / N, 1000.0f * DtMax, Box.GetSize().X, Box.GetSize().Y, Box.GetSize().Z, Jerk, FMath::Sqrt(JerkSum / FMath::Max(N - 2, 1)), Flips, Steps, RotJerk, GunJerk);
			// the elbows on the body: how far each moves at worst in a frame, how hard it turns (second differences), how
			// often its motion turns back (a twitch turns back every frame or two)
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const TArray<FVector>& E = Side ? Probe->ElbowR : Probe->ElbowL;
				float Step = 0.0f, EJerk = 0.0f;
				int32 EFlips = 0, ESteps = 0;
				FBox EBox(ForceInit);
				for (int32 i = 0; i < E.Num(); ++i)
				{
					EBox += E[i];
					if (i >= 1)
					{
						Step = FMath::Max(Step, static_cast<float>((E[i] - E[i - 1]).Size()));
					}
					if (i >= 2)
					{
						EJerk = FMath::Max(EJerk, static_cast<float>((E[i] - 2.0 * E[i - 1] + E[i - 2]).Size()));
						const FVector A = E[i] - E[i - 1], B = E[i - 1] - E[i - 2];
						for (int32 k = 0; k < 3; ++k)
						{
							if (FMath::Abs(A[k]) > 0.05 && FMath::Abs(B[k]) > 0.05)
							{
								++ESteps;
								EFlips += A[k] * B[k] < 0.0 ? 1 : 0;
							}
						}
					}
				}
				UE_LOG(LogShatteredOrbit, Display, TEXT("ELBOW %s %s: moves %.2f x %.2f x %.2f cm, %.2f cm a frame at most, jerks %.2f cm a frame at worst, turns back %d of %d steps"),
					*Probe->Label, Side ? TEXT("right") : TEXT("left"), EBox.GetSize().X, EBox.GetSize().Y, EBox.GetSize().Z, Step, EJerk, EFlips, ESteps);
			}
		};
		Do(6.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			if (USOInventoryComponent* Inv = SOFindInventory(this))
			{
				Inv->bPersist = false;
			}
			View(ESOViewMode::FirstPerson);
			if (ASOCharacter* H = Hero())
			{
				H->EyeFromHead.Z -= Drop;
				// open floor, 16 m clear every way (a walk into a box climbs it: the camera goes up and over)
				*Home = H->GetActorLocation();
				const FVector Feet = H->GetActorLocation() - FVector(0.0f, 0.0f, H->GetSimpleCollisionHalfHeight());
				FCollisionQueryParams Q(SCENE_QUERY_STAT(ShakeSpot), false, H);
				TArray<AActor*> Carried;
				H->GetAttachedActors(Carried, true, true);
				Q.AddIgnoredActors(Carried);
				bool bFound = false;
				for (float Ring = 0.0f; Ring <= 8000.0f && !bFound; Ring += 600.0f)
				{
					for (int32 k = 0; k < (Ring > 0.0f ? 16 : 1) && !bFound; ++k)
					{
						const FVector At = Feet + FRotator(0.0f, k * 22.5f, 0.0f).Vector() * Ring;
						FHitResult Floor;
						if (GetWorld()->LineTraceSingleByChannel(Floor, At + FVector(0, 0, 300), At - FVector(0, 0, 400), ECC_Visibility, Q)
							&& !GetWorld()->OverlapAnyTestByChannel(Floor.ImpactPoint + FVector(0, 0, 170), FQuat::Identity, ECC_Visibility, FCollisionShape::MakeBox(FVector(800.0f, 800.0f, 125.0f)), Q))
						{
							*Home = Floor.ImpactPoint + FVector(0, 0, H->GetSimpleCollisionHalfHeight() + 2.0f);
							bFound = true;
						}
					}
				}
				UE_LOG(LogShatteredOrbit, Display, TEXT("Shake probe: %s"), bFound ? TEXT("open floor found") : TEXT("no open floor: where the player stands"));
			}
			if (Fov > 1.0f)
			{
				if (USOGameUserSettings* GS = Cast<USOGameUserSettings>(GEngine ? GEngine->GetGameUserSettings() : nullptr))
				{
					GS->FieldOfView = Fov;
				}
			}
			SetViewTarget(Hero());
			if (MaxFps > 1.0f)
			{
				ConsoleCommand(FString::Printf(TEXT("t.MaxFPS %.0f"), MaxFps));
			}
		});
		for (const FString& Gun : Guns)
		{
			Act([=, this]()
			{
				CaptureMove = FVector2D::ZeroVector;
				if (ASOCharacter* H = Hero())
				{
					FRandomStream Rng(FCrc::StrCrc32(*Gun));
					FSOWeaponInstance Wi = USOLootLibrary::MakeWeapon(FName(*Gun), 2, 20, Rng);
					Wi.Sight = TEXT("reflex");
					H->EquipInstance(Wi);
					H->CancelCombat();
				}
				View(ESOViewMode::FirstPerson);
			});
			auto Phase = [=, this](const FString& What, TFunction<void()> Setup, float Seconds)
			{
				Act([=, this]()
				{
					if (ASOCharacter* H = Hero())
					{
						H->SetActorLocation(*Home, false, nullptr, ETeleportType::TeleportPhysics);
						H->GetCharacterMovement()->StopMovementImmediately();
					}
					Setup();
				});
				Do(1.0f, [=]() { Start(FString::Printf(TEXT("%s %s"), *Gun, *What)); });
				Do(Seconds, [=]() { Stop(); });
			};
			Phase(TEXT("relaxed standing"), [=, this]() { if (ASOCharacter* H = Hero()) { H->CancelCombat(); } }, 2.0f);
			Phase(TEXT("ready standing"), [=, this]() { if (ASOCharacter* H = Hero()) { H->MarkCombat(); } }, 2.0f);
			Phase(TEXT("ready walking"), [=, this]() { if (ASOCharacter* H = Hero()) { H->MarkCombat(); } CaptureMove = FVector2D(0.0f, 1.0f); }, 1.5f);
			Phase(TEXT("relaxed walking back"), [=, this]() { if (ASOCharacter* H = Hero()) { H->CancelCombat(); } CaptureMove = FVector2D(0.0f, -1.0f); }, 1.5f);
			Phase(TEXT("aimed standing"), [=, this]() { CaptureMove = FVector2D::ZeroVector; Aim(true); }, 2.0f);
			Phase(TEXT("aimed strafing"), [=, this]() { CaptureMove = FVector2D(1.0f, 0.0f); }, 1.2f);
			Phase(TEXT("ready turning"), [=, this]() { CaptureMove = FVector2D::ZeroVector; Aim(false); if (ASOCharacter* H = Hero()) { H->MarkCombat(); } CaptureTurn = -60.0f; }, 1.5f);
			// the moments between: coming up from relaxed, onto the sights and off them (sampled from the press)
			auto Moment = [=, this](const FString& What, TFunction<void()> Setup, TFunction<void()> Press, float Seconds)
			{
				Act([=, this]()
				{
					if (ASOCharacter* H = Hero())
					{
						H->SetActorLocation(*Home, false, nullptr, ETeleportType::TeleportPhysics);
						H->GetCharacterMovement()->StopMovementImmediately();
					}
					CaptureTurn = 0.0f;
					Setup();
				});
				Do(1.2f, [=]() { Start(FString::Printf(TEXT("%s %s"), *Gun, *What)); Press(); });
				Do(Seconds, [=]() { Stop(); });
			};
			if (FParse::Param(FCommandLine::Get(), TEXT("SOShakeFrames")))
			{
				Act([=, this]()
				{
					if (ASOCharacter* H = Hero())
					{
						H->SetActorLocation(*Home, false, nullptr, ETeleportType::TeleportPhysics);
						H->GetCharacterMovement()->StopMovementImmediately();
						H->MarkCombat();
					}
					CaptureTurn = 0.0f;
				});
				Do(1.2f, [=, this]() { Aim(true); });
				for (int32 f = 0; f < 12; ++f)
				{
					Snap(0.0f, FString::Printf(TEXT("sk_%s_sights_%02d"), *Gun, f));
				}
				Do(0.6f, [=, this]() { Aim(false); if (ASOCharacter* H = Hero()) { H->MarkCombat(); } CaptureMove = FVector2D(0.0f, 1.0f); });
				Do(0.6f, []() {});
				for (int32 f = 0; f < 12; ++f)
				{
					Snap(0.0f, FString::Printf(TEXT("sk_%s_walk_%02d"), *Gun, f));
				}
				Act([=, this]() { CaptureMove = FVector2D::ZeroVector; });
			}
			Moment(TEXT("coming up to the ready"), [=, this]() { if (ASOCharacter* H = Hero()) { H->CancelCombat(); } }, [=, this]() { if (ASOCharacter* H = Hero()) { H->MarkCombat(); } }, 0.8f);
			Moment(TEXT("onto the sights"), [=, this]() { if (ASOCharacter* H = Hero()) { H->MarkCombat(); } }, [=, this]() { Aim(true); }, 0.6f);
			Moment(TEXT("off the sights"), []() {}, [=, this]() { Aim(false); }, 0.6f);
			Phase(TEXT("ready standing, the hand on the mouse"), [=, this]() { if (ASOCharacter* H = Hero()) { H->MarkCombat(); } Probe->Jitter = 0.08f; }, 2.0f);
			Phase(TEXT("aimed standing, the hand on the mouse"), [=, this]() { Aim(true); Probe->Jitter = 0.08f; }, 2.0f);
			Phase(TEXT("ready walking, the hand on the mouse"), [=, this]() { Aim(false); if (ASOCharacter* H = Hero()) { H->MarkCombat(); } Probe->Jitter = 0.08f; CaptureMove = FVector2D(0.0f, 1.0f); }, 1.5f);
			Act([=, this]() { Probe->Jitter = 0.0f; CaptureMove = FVector2D::ZeroVector; });
			// (more of what a player does: aimed on the move, a fast turn, turning while walking, looking down and back up,
			// crouched, sprinting)
			Phase(TEXT("aimed walking"), [=, this]() { if (ASOCharacter* H = Hero()) { H->MarkCombat(); } Aim(true); CaptureMove = FVector2D(0.0f, 1.0f); }, 1.5f);
			Phase(TEXT("ready fast turning"), [=, this]() { Aim(false); CaptureMove = FVector2D::ZeroVector; if (ASOCharacter* H = Hero()) { H->MarkCombat(); } CaptureTurn = -240.0f; }, 1.5f);
			Phase(TEXT("ready walking turning"), [=, this]() { if (ASOCharacter* H = Hero()) { H->MarkCombat(); } CaptureTurn = -90.0f; CaptureMove = FVector2D(0.0f, 1.0f); }, 1.5f);
			Phase(TEXT("ready looking down and up"), [=, this]() { CaptureTurn = 0.0f; CaptureMove = FVector2D::ZeroVector; if (ASOCharacter* H = Hero()) { H->MarkCombat(); } Probe->Sweep = 50.0f; Probe->SweepTime = 0.0f; }, 2.0f);
			Phase(TEXT("relaxed looking down and up"), [=, this]() { if (ASOCharacter* H = Hero()) { H->CancelCombat(); } Probe->Sweep = 50.0f; Probe->SweepTime = 0.0f; }, 2.0f);
			Phase(TEXT("crouched walking"), [=, this]() { Probe->Sweep = 0.0f; Look(0.0f); if (ASOCharacter* H = Hero()) { H->MarkCombat(); H->Crouch(); } CaptureMove = FVector2D(0.0f, 1.0f); }, 1.5f);
			Phase(TEXT("sprinting"), [=, this]() { if (ASOCharacter* H = Hero()) { H->UnCrouch(); H->HandleSprintPressed(); } CaptureMove = FVector2D(0.0f, 1.0f); }, 1.5f);
			Act([=, this]() { if (ASOCharacter* H = Hero()) { H->HandleSprintReleased(); } CaptureMove = FVector2D::ZeroVector; });
			// third person (how the others see the body): the elbows above all
			Phase(TEXT("third person aimed"), [=, this]() { CaptureTurn = 0.0f; View(ESOViewMode::ThirdPerson); Aim(true); }, 2.0f);
			Phase(TEXT("third person ready turning"), [=, this]() { Aim(false); if (ASOCharacter* H = Hero()) { H->MarkCombat(); } CaptureTurn = -90.0f; }, 1.5f);
			Phase(TEXT("third person aimed looking down turning"), [=, this]() { Aim(true); Look(-50.0f); CaptureTurn = 90.0f; }, 1.5f);
			Phase(TEXT("third person ready walking"), [=, this]() { Aim(false); Look(0.0f); CaptureTurn = 0.0f; if (ASOCharacter* H = Hero()) { H->MarkCombat(); } CaptureMove = FVector2D(0.0f, 1.0f); }, 1.5f);
			Phase(TEXT("third person aimed strafing"), [=, this]() { Aim(true); CaptureMove = FVector2D(1.0f, 0.0f); }, 1.5f);
			Phase(TEXT("third person relaxed walking"), [=, this]() { Aim(false); if (ASOCharacter* H = Hero()) { H->CancelCombat(); } CaptureMove = FVector2D(0.0f, 1.0f); }, 1.5f);
			Act([=, this]() { Aim(false); Look(0.0f); View(ESOViewMode::FirstPerson); CaptureMove = FVector2D::ZeroVector; CaptureTurn = 0.0f; });
			Do(0.8f, []() {});
		}
		Do(0.5f, [Probe]() { FTSTicker::GetCoreTicker().RemoveTicker(Probe->Handle); });
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 49)
	{
		// The gun from the player's own eyes, standing and walking, relaxed and at the ready (the owner, 2026-11-23:
		// "weapons are not very visible, i think the camera is too high so lower it a bit maybe so we see more of the gun
		// when idle/walking"; files gv_<gun>_<relaxed|ready>_<still|walk>_d<drop>): GUNVIEW lines say how much of the gun
		// is in the picture (points through its bounds), how much of the picture its seen part spans and how far down it
		// begins. -SOGuns=<archetype>[,...]; -SOEyeDrop=<cm> lowers the camera on the head further for the run (to compare).
		FString List = TEXT("rifle,smg,pistol,shotgun,hmg,sniper");
		FParse::Value(FCommandLine::Get(), TEXT("SOGuns="), List, false);
		TArray<FString> Guns;
		List.ParseIntoArray(Guns, TEXT(","));
		float Drop = 0.0f;
		FParse::Value(FCommandLine::Get(), TEXT("SOEyeDrop="), Drop);
		const int32 DropTag = FMath::RoundToInt(Drop);
		// (-SOLookPitch=<deg>: the view pitched for every picture: the framed camera sits back in the head, and looking
		// down it must not see into its own body)
		float LookPitch = 0.0f;
		if (FParse::Value(FCommandLine::Get(), TEXT("SOLookPitch="), LookPitch))
		{
			SetControlRotation(FRotator(LookPitch, GetControlRotation().Yaw, 0.0f));
		}
		auto GunView = [this, Hero](const FString& Label)
		{
			const ASOCharacter* H = Hero();
			const ASOWeapon* W = H ? H->GetWeapon() : nullptr;
			const USOGunRigComponent* Rig = W ? W->GetRig() : nullptr;
			int32 SX = 0, SY = 0;
			GetViewportSize(SX, SY);
			if (!Rig || !H->GetViewmodel() || SX <= 0 || SY <= 0)
			{
				return true;
			}
			const FBox B = Rig->GetRigBounds();
			const FTransform T = H->GetViewmodel()->GetComponentTransform();   // (the gun's frame: the hold)
			int32 In = 0, All = 0;
			FBox2D Seen(ForceInit);
			for (int32 i = 0; i <= 15; ++i)
			{
				for (int32 j = 0; j <= 2; ++j)
				{
					for (int32 k = 0; k <= 2; ++k)
					{
						const FVector Local(FMath::Lerp(B.Min.X, B.Max.X, i / 15.0), FMath::Lerp(B.Min.Y, B.Max.Y, j / 2.0), FMath::Lerp(B.Min.Z, B.Max.Z, k / 2.0));
						FVector2D S;
						++All;
						if (ProjectWorldLocationToScreen(T.TransformPosition(Local), S, false) && S.X >= 0.0 && S.Y >= 0.0 && S.X <= SX && S.Y <= SY)
						{
							++In;
							Seen += S;
						}
					}
				}
			}
			UE_LOG(LogShatteredOrbit, Display, TEXT("GUNVIEW %s: %.0f %% of the gun in the picture, its seen part %.0f %% across and %.0f %% up the picture, from %.0f %% down (the eyes %.1f above the head joint; the camera framed %.1f behind, %.1f beside, %.1f under them)"),
				*Label, 100.0f * In / FMath::Max(All, 1), Seen.bIsValid ? 100.0f * static_cast<float>(Seen.Max.X - Seen.Min.X) / SX : 0.0f,
				Seen.bIsValid ? 100.0f * static_cast<float>(Seen.Max.Y - Seen.Min.Y) / SY : 0.0f, Seen.bIsValid ? 100.0f * static_cast<float>(Seen.Min.Y) / SY : 100.0f,
				H->EyeFromHead.Z, H->GetFrameBack(), H->GetFrameSide(), H->GetFrameDrop());
			return true;
		};
		TSharedRef<FVector> Start = MakeShared<FVector>(FVector::ZeroVector);
		TSharedRef<FRotator> Facing = MakeShared<FRotator>(FRotator::ZeroRotator);
		Do(6.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			if (USOInventoryComponent* Inv = SOFindInventory(this))
			{
				Inv->bPersist = false;
			}
			View(ESOViewMode::FirstPerson);
			if (ASOCharacter* H = Hero())
			{
				H->EyeFromHead.Z -= Drop;
				*Start = H->GetActorLocation();
				*Facing = FRotator(LookPitch, GetControlRotation().Yaw, 0.0f);
			}
			SetViewTarget(Hero());
		});
		for (const FString& Gun : Guns)
		{
			const FString Pre = FString::Printf(TEXT("gv_%s"), *Gun);
			auto Back = [=, this]()
			{
				CaptureMove = FVector2D::ZeroVector;
				if (ASOCharacter* H = Hero())
				{
					H->SetActorLocation(*Start, false, nullptr, ETeleportType::TeleportPhysics);
					H->GetCharacterMovement()->StopMovementImmediately();
				}
				SetControlRotation(*Facing);
			};
			Act([=, this]()
			{
				Back();
				if (ASOCharacter* H = Hero())
				{
					FRandomStream Rng(FCrc::StrCrc32(*Gun));
					H->EquipInstance(USOLootLibrary::MakeWeapon(FName(*Gun), 2, 20, Rng));
					H->CancelCombat();
				}
			});
			// relaxed (out of a fight): standing, then walking forward
			Snap(2.0f, FString::Printf(TEXT("%s_relaxed_still_d%d"), *Pre, DropTag), [=]() { return GunView(FString::Printf(TEXT("%s relaxed standing"), *Gun)); });
			Act([=, this]() { CaptureMove = FVector2D(0.0f, 1.0f); });
			Snap(0.9f, FString::Printf(TEXT("%s_relaxed_walk_d%d"), *Pre, DropTag), [=]() { return GunView(FString::Printf(TEXT("%s relaxed walking"), *Gun)); });
			// at the ready (a fight on): standing, then walking forward
			Act([=, this]() { Back(); if (ASOCharacter* H = Hero()) { H->MarkCombat(); } });
			Snap(1.2f, FString::Printf(TEXT("%s_ready_still_d%d"), *Pre, DropTag), [=]() { return GunView(FString::Printf(TEXT("%s ready standing"), *Gun)); });
			Act([=, this]() { if (ASOCharacter* H = Hero()) { H->MarkCombat(); } CaptureMove = FVector2D(0.0f, 1.0f); });
			Snap(0.9f, FString::Printf(TEXT("%s_ready_walk_d%d"), *Pre, DropTag), [=]() { return GunView(FString::Printf(TEXT("%s ready walking"), *Gun)); });
			Act([=, this]() { Back(); if (ASOCharacter* H = Hero()) { H->CancelCombat(); } });
			Do(0.8f, []() {});
		}
		Do(0.5f, []() {});
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 53)
	{
		// The reload SEEN (the owner, 2026-11-24: "During reloads most guns are either not visible in the screen or they're
		// facing the wrong way ... so reload is visible and the player can see the magazine fully"; files rl_<gun>_<n>): a
		// reload from empty from the player's own eyes at six moments, and once from beside the body (how others see it).
		// -SOGuns=<archetype>[,...]. -SOArmMarks: the side view once more with both arms' BONES marked on the body
		// (rl_<gun>_bones; the owner, 2026-11-27: "humans have bones ... mark where they are in the body"): the shoulder,
		// the elbow, the wrist and the knuckles, the upper arm, the forearm and the hand's own line between them, each
		// coloured by how much of its range it uses (SOArmBones: green under 70 %, amber to the edge, red past it: the
		// upper arm by its turn about itself and the elbow's hinge, the forearm by its twist, the hand by the wrist), and
		// the measures in the log (ARMMARK lines).
		// The moments are taken by the reload's OWN clock, as shares of each gun's reload (RELOADSNAP lines say when), with
		// time slowed (-SOReloadSlow=, 0.2): a picture costs a frame or two, and counted from the last picture at full
		// speed the six ran up to a second late and missed the magazine going in. The side views are taken at the third
		// moment with the body and its gun held still (their own time stopped). -SOReloadShare=<share>,... or -SOReloadAt=<s>,...: moments of one's own
		// choosing, from the eyes only, slowed to 0.1 (a part of a reload looked at closely: the hand's way to a handle, a
		// magazine coming up from the pouch).
		FString List = TEXT("rifle,carbine,dmr,ksmg,pistol,auto,smg,pump,revolver,bolt,sniper,shotgun,hmg,rocket");
		FParse::Value(FCommandLine::Get(), TEXT("SOGuns="), List, false);
		TArray<FString> Guns;
		List.ParseIntoArray(Guns, TEXT(","));
		// (the hand going to the magazine, the magazine out, the fresh one coming in, seated, the handle, the way back)
		TArray<float> Moments = { 0.12f, 0.27f, 0.48f, 0.56f, 0.74f, 0.9f };
		FString MomentList;
		const bool bSeconds = FParse::Value(FCommandLine::Get(), TEXT("SOReloadAt="), MomentList, false);
		const bool bOwnMoments = bSeconds || FParse::Value(FCommandLine::Get(), TEXT("SOReloadShare="), MomentList, false);
		const bool bShares = !bSeconds;
		float Slow = bOwnMoments ? 0.1f : 0.2f;
		FParse::Value(FCommandLine::Get(), TEXT("SOReloadSlow="), Slow);
		Slow = FMath::Clamp(Slow, 0.01f, 1.0f);
		if (bOwnMoments)
		{
			TArray<FString> Parts;
			MomentList.ParseIntoArray(Parts, TEXT(","));
			Moments.Reset();
			for (const FString& Part : Parts)
			{
				Moments.Add(FCString::Atof(*Part));
			}
		}
		auto Beside = [this, Hero](bool bOn)
		{
			ASOCharacter* H = Hero();
			if (!H || !bOn)
			{
				SetViewTarget(H);
				return;
			}
			if (!CaptureCamera)
			{
				CaptureCamera = GetWorld()->SpawnActor<ACameraActor>();
			}
			const FVector Focus = H->GetMesh()->GetBoneLocation(TEXT("spine")) + FVector(0.0f, 0.0f, 25.0f);
			const FRotator Around(0.0f, H->GetActorRotation().Yaw + 40.0f, 0.0f);
			const FVector Eye = Focus + Around.Vector() * 230.0f + FVector(0.0f, 0.0f, 15.0f);
			CaptureCamera->SetActorLocationAndRotation(Eye, (Focus - Eye).Rotation());
			if (ACameraActor* C = Cast<ACameraActor>(CaptureCamera))
			{
				C->GetCameraComponent()->SetFieldOfView(45.0f);
				C->GetCameraComponent()->SetConstraintAspectRatio(false);
			}
			SetViewTarget(CaptureCamera);
		};
		const bool bArmMarks = FParse::Param(FCommandLine::Get(), TEXT("SOArmMarks"));
		auto MarkArms = [this, Hero](const FString& Gun)
		{
			ASOCharacter* H = Hero();
			const USkeletalMeshComponent* Body = H ? H->GetMesh() : nullptr;
			const USkeletalMesh* Mesh = Body ? Body->GetSkeletalMeshAsset() : nullptr;
			if (!Mesh)
			{
				return;
			}
			const TArray<FTransform>& CS = Body->GetComponentSpaceTransforms();
			const FTransform ToWorld = Body->GetComponentTransform();
			const int32 Chest = Body->GetBoneIndex(TEXT("chest"));
			if (!CS.IsValidIndex(Chest))
			{
				return;
			}
			const FQuat ChestTurn = CS[Chest].GetRotation() * FAnimationRuntime::GetComponentSpaceTransformRefPose(Mesh->GetRefSkeleton(), Chest).GetRotation().Inverse();
			const FVector Fwd = ChestTurn.RotateVector(FVector(0.0f, 1.0f, 0.0f)), Up = ChestTurn.RotateVector(FVector(0.0f, 0.0f, 1.0f));
			static const SOArmBones::FRange Human;
			FString Line = FString::Printf(TEXT("ARMMARK %s:"), *Gun);
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const bool bLeft = Side == 1;
				auto At = [&](const TCHAR* Base, FVector& Out)
				{
					const int32 I = Body->GetBoneIndex(*FString::Printf(TEXT("%s_%s"), Base, bLeft ? TEXT("L") : TEXT("R")));
					Out = CS.IsValidIndex(I) ? CS[I].GetLocation() : FVector::ZeroVector;
					return CS.IsValidIndex(I);
				};
				FVector S, E, W, K, I, P;
				if (!At(TEXT("upperarm"), S) || !At(TEXT("forearm"), E) || !At(TEXT("hand"), W) || !At(TEXT("middle_01"), K) || !At(TEXT("index_01"), I) || !At(TEXT("pinky_01"), P))
				{
					continue;
				}
				const SOArmBones::FArm Arm = SOArmBones::Measure(S, E, W, K - W, I - P, bLeft, Fwd, Up);
				auto Colour = [](float Share) { return Share > 1.0f ? FColor(255, 40, 30) : (Share > 0.7f ? FColor(255, 190, 30) : FColor(60, 230, 90)); };
				auto World = [&](const FVector& At) { return ToWorld.TransformPosition(At); };
				const float Life = 0.12f;                               // (the world's seconds, slowed: long enough for the picture's frame, gone before the next moment)
				DrawDebugLine(GetWorld(), World(S), World(E), Colour(FMath::Max(Arm.TurnStrain(Human), Arm.Elbow / Human.Elbow)), false, Life, SDPG_Foreground, 0.9f);
				DrawDebugLine(GetWorld(), World(E), World(W), Colour(Arm.TwistStrain(Human)), false, Life, SDPG_Foreground, 0.9f);
				DrawDebugLine(GetWorld(), World(W), World(K), Colour(Arm.WristStrain(Human)), false, Life, SDPG_Foreground, 0.9f);
				DrawDebugLine(GetWorld(), World(P), World(I), Colour(Arm.WristStrain(Human)), false, Life, SDPG_Foreground, 0.5f);
				for (const FVector& Joint : { S, E, W })
				{
					DrawDebugPoint(GetWorld(), World(Joint), 13.0f, FColor::White, false, Life, SDPG_Foreground);
				}
				DrawDebugPoint(GetWorld(), World(K), 8.0f, FColor::White, false, Life, SDPG_Foreground);
				Line += FString::Printf(TEXT(" %s elbow %.0f of 150, forearm twist %.0f (-80..85), wrist to the palm %.0f (-68..75) and sideways %.0f (-35..20): %.0f %% of its range, upper arm turned %.0f (-75..95) |"),
					bLeft ? TEXT("LEFT") : TEXT("RIGHT"), Arm.Elbow, Arm.Twist, Arm.Flex, Arm.Deviate, 100.0f * Arm.WristStrain(Human), Arm.Turn);
			}
			UE_LOG(LogTemp, Display, TEXT("%s"), *Line);
		};
		Do(6.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			if (USOInventoryComponent* Inv = SOFindInventory(this))
			{
				Inv->bPersist = false;
			}
			View(ESOViewMode::FirstPerson);
		});
		for (const FString& Gun : Guns)
		{
			Act([=, this]()
			{
				if (ASOCharacter* H = Hero())
				{
					FRandomStream Rng(FCrc::StrCrc32(*Gun));
					FSOWeaponInstance Wi = USOLootLibrary::MakeWeapon(FName(*Gun), 2, 20, Rng);
					Wi.Sight = TEXT("default");
					H->EquipInstance(Wi);
					H->MarkCombat();
				}
				Beside(false);
			});
			Do(1.3f, [=, this]() { if (ASOCharacter* H = Hero()) { H->MarkCombat(); } });
			Act([=, this]() { EmptyReload(); });
			Act([=, this]() { UGameplayStatics::SetGlobalTimeDilation(this, Slow); });
			int32 N = 0;
			for (const float At : Moments)
			{
				// (by the reload's own clock: a picture costs a frame or two, and counted from the last picture the moments
				// ran late, more with each one)
				const int32 Number = ++N;
				Snap(0.0f, FString::Printf(TEXT("rl_%s_%d"), *Gun, Number), [=, this]()
				{
					const ASOCharacter* H = Hero();
					const ASOWeapon* W = H ? H->GetWeapon() : nullptr;
					const float Elapsed = W ? W->GetReloadProgress() * W->GetReloadDuration() : 0.0f;
					if (W && W->IsReloading() && (bShares ? W->GetReloadProgress() : Elapsed) < At)
					{
						return false;
					}
					UE_LOG(LogTemp, Display, TEXT("RELOADSNAP %s %d: %.3f s of %.3f"), *Gun, Number, Elapsed, W ? W->GetReloadDuration() : 0.0f);
					if (Number == 3 && !bOwnMoments)
					{
						// (the body and its gun HELD STILL from this very frame, their own time all but stopped: the views
						// from beside are of the SAME moment, and the marks lie on the pose they were measured from. The
						// world's time slowed instead, as it first was, does not hold them: this series steps on a timer of
						// the world's own time, so every cue cost the reload six hundredths of a second however slow, and
						// the side view showed the next move, the marks the one after)
						if (ASOCharacter* Body = Hero())
						{
							Body->CustomTimeDilation = 0.0005f;
							if (AActor* Held = Body->GetWeapon())
							{
								Held->CustomTimeDilation = 0.0005f;
							}
						}
					}
					return true;
				});
				if (Number == 3 && !bOwnMoments)
				{
					Act([=, this]() { Beside(true); });
					Snap(0.0f, FString::Printf(TEXT("rl_%s_side"), *Gun));
					if (bArmMarks)
					{
						Act([=, this]() { MarkArms(Gun); });
						Snap(0.0f, FString::Printf(TEXT("rl_%s_bones"), *Gun));
					}
					Act([=, this]() { Beside(false); });
					// (the eye adapts back to its own view before the reload goes on, at the world's own pace: slowed, it
					// was still on the side view's exposure a moment later, and every fourth picture came out washed)
					Act([=, this]() { UGameplayStatics::SetGlobalTimeDilation(this, 1.0f); });
					Do(1.5f, [=, this]() { UGameplayStatics::SetGlobalTimeDilation(this, Slow); });
					Act([=, this]()
					{
						if (ASOCharacter* Body = Hero())
						{
							Body->CustomTimeDilation = 1.0f;
							if (AActor* Held = Body->GetWeapon())
							{
								Held->CustomTimeDilation = 1.0f;
							}
						}
					});
				}
			}
			Act([=, this]() { UGameplayStatics::SetGlobalTimeDilation(this, 1.0f); });
			Do(1.6f, [=, this]() { if (ASOCharacter* H = Hero()) { H->CancelCombat(); } });
		}
		Do(0.5f, []() {});
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 48)
	{
		// The gun in the hands (the owner's ULTIMATE rule, 2026-11-23: "all players hands must always at all times be on
		// this [the handle] ... to ensure we get no floating guns"; files ih_<gun>_*): from the player's own eyes (first
		// person: the game) and beside and in front of the body (how others see it): at the ready, on the sights (the cheek
		// on the stock), a reload from empty at seven moments; then a burst, a strafe each way and the sights in and out
		// (the owner: "the gun or its scope will double"). Each picture logs INHAND: every hand's distance from its hold
		// and the palm's gap. -SOGuns=<archetype>[,...].
		FString List = TEXT("rifle,auto,smg,pistol,shotgun,sniper,hmg,rocket");
		FParse::Value(FCommandLine::Get(), TEXT("SOGuns="), List, false);
		TArray<FString> Guns;
		List.ParseIntoArray(Guns, TEXT(","));
		auto Cam = [this, Hero](int32 Which)
		{
			ASOCharacter* H = Hero();
			if (!H || Which < 0)
			{
				SetViewTarget(H);
				return;
			}
			if (!CaptureCamera)
			{
				CaptureCamera = GetWorld()->SpawnActor<ACameraActor>();
			}
			// 0 beside the firing side, 1 in front and to the right
			const FVector Focus = H->GetMesh()->GetBoneLocation(TEXT("spine")) + FVector(0.0f, 0.0f, 20.0f);
			const FRotator Around(0.0f, H->GetActorRotation().Yaw + (Which == 0 ? 95.0f : 30.0f), 0.0f);
			const FVector Eye = Focus + Around.Vector() * 260.0f + FVector(0.0f, 0.0f, 10.0f);
			CaptureCamera->SetActorLocationAndRotation(Eye, (Focus - Eye).Rotation());
			if (ACameraActor* C = Cast<ACameraActor>(CaptureCamera))
			{
				C->GetCameraComponent()->SetFieldOfView(45.0f);
				C->GetCameraComponent()->SetConstraintAspectRatio(false);
			}
			SetViewTarget(CaptureCamera);
		};
		auto InHand = [this, Hero](const FString& Label)
		{
			const ASOCharacter* H = Hero();
			const ASOWeapon* W = H ? H->GetWeapon() : nullptr;
			const USOGunRigComponent* Rig = W ? W->GetRig() : nullptr;
			if (!Rig || !H->GetMesh())
			{
				return true;
			}
			FTransform R, L;
			Rig->GetHandTargets(R, L);
			const USkeletalMeshComponent* M = H->GetMesh();
			const float OffR = static_cast<float>(FVector::Dist(M->GetBoneLocation(TEXT("hand_R")), R.GetLocation()));
			const float OffL = static_cast<float>(FVector::Dist(M->GetBoneLocation(TEXT("hand_L")), L.GetLocation()));
			const USOLocomotionAnimInstance::FHoldReport Rep = USOLocomotionAnimInstance::MeasureHold(Rig, M);
			const float* G = W->GetPose().Gun;
			UE_LOG(LogShatteredOrbit, Display, TEXT("INHAND %s: reload %d firing hand %.1f cm off its hold, palm %.1f | support %.1f cm off, palm %.1f | reach %.2f/%.2f | gun moves %.2f %.2f %.2f %.2f %.2f %.2f"),
				*Label, W->IsReloading() ? 1 : 0, OffR, Rep.PalmGap[0], OffL, Rep.PalmGap[1], Rep.Reach[0], Rep.Reach[1], G[0], G[1], G[2], G[3], G[4], G[5]);
			return true;
		};
		Do(6.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			if (USOInventoryComponent* Inv = SOFindInventory(this))
			{
				Inv->bPersist = false;
			}
			View(ESOViewMode::FirstPerson);
		});
		for (const FString& Gun : Guns)
		{
			Act([=, this]()
			{
				if (ASOCharacter* H = Hero())
				{
					FRandomStream Rng(FCrc::StrCrc32(*Gun));
					FSOWeaponInstance Wi = USOLootLibrary::MakeWeapon(FName(*Gun), 2, 20, Rng);
					Wi.Sight = TEXT("reflex");                      // (a reflex sight where the gun takes one: the owner's doubled sight)
					H->EquipInstance(Wi);
					H->MarkCombat();
				}
				Cam(-1);
			});
			Do(1.2f, [=, this]() { if (ASOCharacter* H = Hero()) { H->MarkCombat(); } });
			Snap(0.1f, FString::Printf(TEXT("ih_%s_ready_cam"), *Gun), [=]() { return InHand(FString::Printf(TEXT("%s ready"), *Gun)); });
			Act([=, this]() { Cam(0); });
			Snap(0.0f, FString::Printf(TEXT("ih_%s_ready_side"), *Gun));
			// on the sights, standing: the cheek on the stock, from the eyes and from beside and in front
			Act([=, this]() { Cam(-1); Aim(true); });
			Snap(0.9f, FString::Printf(TEXT("ih_%s_aim_cam"), *Gun), [=]() { return InHand(FString::Printf(TEXT("%s aimed"), *Gun)); });
			Act([=, this]() { Cam(0); });
			Snap(0.0f, FString::Printf(TEXT("ih_%s_aim_side"), *Gun));
			Act([=, this]() { Cam(1); });
			Snap(0.0f, FString::Printf(TEXT("ih_%s_aim_front"), *Gun));
			Act([=, this]() { Cam(-1); Aim(false); });
			Do(0.6f, []() {});
			// looking far down and far up (the hands stay on the gun)
			for (const float Pitch : { -60.0f, 60.0f })
			{
				Act([=, this]() { SetControlRotation(FRotator(Pitch, GetControlRotation().Yaw, 0.0f)); if (ASOCharacter* H = Hero()) { H->MarkCombat(); } });
				Snap(0.7f, FString::Printf(TEXT("ih_%s_look_%s_cam"), *Gun, Pitch < 0.0f ? TEXT("down") : TEXT("up")),
					[=]() { return InHand(FString::Printf(TEXT("%s look %s"), *Gun, Pitch < 0.0f ? TEXT("down") : TEXT("up"))); });
				Act([=, this]() { Cam(0); });
				Snap(0.0f, FString::Printf(TEXT("ih_%s_look_%s_side"), *Gun, Pitch < 0.0f ? TEXT("down") : TEXT("up")));
				Act([=, this]() { Cam(-1); });
			}
			Act([=, this]() { SetControlRotation(FRotator(0.0f, GetControlRotation().Yaw, 0.0f)); });
			Do(0.6f, []() {});
			// a reload from empty, seven moments, each from the player's camera, beside the body and in front
			Act([=, this]() { EmptyReload(); });
			float Last = 0.0f;
			for (const float At : { 0.15f, 0.4f, 0.7f, 1.0f, 1.4f, 1.9f, 2.5f })
			{
				const int32 Moment = FMath::RoundToInt(At * 100.0f);
				Do(At - Last, [=, this]() { Cam(-1); });
				Snap(0.0f, FString::Printf(TEXT("ih_%s_reload_%03d_cam"), *Gun, Moment), [=]() { return InHand(FString::Printf(TEXT("%s reload %.2f"), *Gun, At)); });
				Act([=, this]() { Cam(0); });
				Snap(0.0f, FString::Printf(TEXT("ih_%s_reload_%03d_side"), *Gun, Moment));
				Act([=, this]() { Cam(1); });
				Snap(0.0f, FString::Printf(TEXT("ih_%s_reload_%03d_front"), *Gun, Moment));
				Last = At + 0.2f;                                    // (the two Acts and three Snaps between moments)
			}
			Do(1.5f, [=, this]() { Cam(-1); });
			// a burst, a strafe each way, the sights in and out: from the player's own camera
			Act([=, this]() { Fire(true); });
			Do(0.35f, [=, this]() { Fire(false); CaptureMove = FVector2D(-1.0f, 0.0f); });
			Snap(0.4f, FString::Printf(TEXT("ih_%s_strafe_l_cam"), *Gun), [=]() { return InHand(FString::Printf(TEXT("%s strafe left"), *Gun)); });
			Act([=, this]() { Aim(true); });
			Snap(0.35f, FString::Printf(TEXT("ih_%s_strafe_l_aim_cam"), *Gun), [=]() { return InHand(FString::Printf(TEXT("%s strafe left aimed"), *Gun)); });
			Act([=, this]() { Aim(false); CaptureMove = FVector2D(1.0f, 0.0f); });
			Snap(0.35f, FString::Printf(TEXT("ih_%s_strafe_r_cam"), *Gun), [=]() { return InHand(FString::Printf(TEXT("%s strafe right"), *Gun)); });
			Act([=, this]() { Aim(true); });
			Snap(0.25f, FString::Printf(TEXT("ih_%s_strafe_r_aim_cam"), *Gun), [=]() { return InHand(FString::Printf(TEXT("%s strafe right aimed"), *Gun)); });
			Act([=, this]() { Aim(false); });
			Snap(0.2f, FString::Printf(TEXT("ih_%s_strafe_r_out_cam"), *Gun), [=]() { return InHand(FString::Printf(TEXT("%s strafe right out"), *Gun)); });
			Act([=, this]() { CaptureMove = FVector2D::ZeroVector; if (ASOCharacter* H = Hero()) { H->CancelCombat(); } });
			Do(1.0f, []() {});
		}
		Do(0.5f, []() {});
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 46)
	{
		// The character builder's hairstyles and beards (files hb_<style>_<beard>): the head close, a three-quarter view
		// and the side, turned to the sun, one exposure, nothing carried, no HUD
		auto Head = [this, Hero](float Yaw)
		{
			ASOCharacter* H = Hero();
			if (!H || !H->GetMesh())
			{
				return;
			}
			if (!CaptureCamera)
			{
				CaptureCamera = GetWorld()->SpawnActor<ACameraActor>();
			}
			// (the head's joint is at the skull's base: the face's middle is a few centimetres above and ahead of it)
			const FVector Focus = H->GetMesh()->GetBoneLocation(TEXT("head")) + FVector(0.0f, 0.0f, 4.0f) + H->GetActorForwardVector() * 4.0f;
			const FRotator Around(0.0f, H->GetActorRotation().Yaw + Yaw, 0.0f);
			const FVector Eye = Focus + Around.Vector() * 125.0f + FVector(0.0f, 0.0f, 2.0f);
			CaptureCamera->SetActorLocationAndRotation(Eye, (Focus - Eye).Rotation());
			if (ACameraActor* Cam = Cast<ACameraActor>(CaptureCamera))
			{
				UCameraComponent* C = Cam->GetCameraComponent();
				C->SetFieldOfView(24.0f);
				C->SetConstraintAspectRatio(false);
				float EV = 2.2f;
				FParse::Value(FCommandLine::Get(), TEXT("-SOOutfitEV="), EV);
				C->PostProcessSettings.bOverride_AutoExposureMinBrightness = true;
				C->PostProcessSettings.bOverride_AutoExposureMaxBrightness = true;
				C->PostProcessSettings.AutoExposureMinBrightness = EV;
				C->PostProcessSettings.AutoExposureMaxBrightness = EV;
				C->PostProcessBlendWeight = 1.0f;
			}
			SetViewTarget(CaptureCamera);
		};
		Do(6.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			View(ESOViewMode::ThirdPerson);
			if (USOInventoryComponent* Inv = SOFindInventory(this))
			{
				Inv->bPersist = false;
				Inv->SetBody(TEXT("male"));
			}
			if (ASOHUD* Hud = Cast<ASOHUD>(GetHUD()))
			{
				Hud->bShowHUD = false;
			}
			ASOCharacter* H = Hero();
			if (!H)
			{
				return;
			}
			H->SetEmptyHanded(true);
			for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
			{
				FVector ToSun = -It->GetActorForwardVector();
				ToSun.Z = 0.0f;
				if (ToSun.Normalize())
				{
					const FRotator Face(0.0f, ToSun.Rotation().Yaw - 30.0f, 0.0f);
					SetControlRotation(Face);
					H->SetActorRotation(Face);
				}
				break;
			}
		});
		static const TCHAR* Looks[][2] = { { TEXT("swept"), TEXT("none") }, { TEXT("crop"), TEXT("stubble") },
			{ TEXT("slick"), TEXT("short") }, { TEXT("crop"), TEXT("full") }, { TEXT("swept"), TEXT("full") } };
		for (const auto& L : Looks)
		{
			const FName Style = L[0], Beard = L[1];
			Act([=, this]()
			{
				if (USOInventoryComponent* Inv = SOFindInventory(this))
				{
					Inv->SetHairStyle(Style);
					Inv->SetBeard(Beard);
				}
			});
			Do(1.0f, []() {});
			for (const float Yaw : { 30.0f, 80.0f })
			{
				Act([=]() { Head(Yaw); });
				Snap(1.5f, FString::Printf(TEXT("hb_%s_%s_%d"), *Style.ToString(), *Beard.ToString(), int32(Yaw)));
			}
		}
		Do(0.5f, []() {});
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 45)
	{
		// The male's outfit (files of_<view>), built to the owner's sheet: the whole body round about from front to back,
		// then close on the collar and the gaiter, the chest, the belt, a knee, the boots, a glove; the profile is not
		// saved meanwhile, every piece of the outfit put on
		auto Frame = [this, Hero](float Yaw, float Distance, float Up, float Fov, const TCHAR* Bone, FVector Offset)
		{
			ASOCharacter* H = Hero();
			if (!H || !H->GetMesh())
			{
				return;
			}
			if (!CaptureCamera)
			{
				CaptureCamera = GetWorld()->SpawnActor<ACameraActor>();
			}
			const FVector Fwd = H->GetActorForwardVector(), Right = H->GetActorRightVector();
			const FVector Focus = H->GetMesh()->GetBoneLocation(Bone) + Fwd * Offset.X + Right * Offset.Y + FVector(0.0f, 0.0f, Offset.Z);
			const FRotator Around(0.0f, H->GetActorRotation().Yaw + Yaw, 0.0f);
			const FVector Eye = Focus + Around.Vector() * Distance + FVector(0.0f, 0.0f, Up);
			CaptureCamera->SetActorLocationAndRotation(Eye, (Focus - Eye).Rotation());
			if (ACameraActor* Cam = Cast<ACameraActor>(CaptureCamera))
			{
				UCameraComponent* C = Cam->GetCameraComponent();
				C->SetFieldOfView(Fov);
				C->SetConstraintAspectRatio(false);
				// one exposure for every shot (EV100, -SOOutfitEV=): the eye adapted to each, so the coat came out black
				// from across the range and pale grey up close, and no two pictures could be compared
				float EV = 3.6f;
				FParse::Value(FCommandLine::Get(), TEXT("-SOOutfitEV="), EV);
				C->PostProcessSettings.bOverride_AutoExposureMinBrightness = true;
				C->PostProcessSettings.bOverride_AutoExposureMaxBrightness = true;
				C->PostProcessSettings.AutoExposureMinBrightness = EV;
				C->PostProcessSettings.AutoExposureMaxBrightness = EV;
				C->PostProcessBlendWeight = 1.0f;
			}
			SetViewTarget(CaptureCamera);
		};
		Do(6.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			View(ESOViewMode::ThirdPerson);
			if (USOInventoryComponent* Inv = SOFindInventory(this))
			{
				Inv->bPersist = false;
				Inv->SetBody(TEXT("male"));
				for (const FSOArmorInstance& A : TArray<FSOArmorInstance>(Inv->GetArmor()))
				{
					if (A.Item == TEXT("orion") && !A.bEquipped)
					{
						Inv->EquipArmor(A.Uid);                           // (it toggles: only what is off)
					}
				}
			}
			ASOCharacter* H = Hero();
			if (!H)
			{
				return;
			}
			if (ASOHUD* Hud = Cast<ASOHUD>(GetHUD()))
			{
				Hud->bShowHUD = false;
			}
			// (the guns out of the pictures, in the hands and on the back alike: the body in its own idle)
			H->SetEmptyHanded(true);
			for (TActorIterator<ASOWeapon> It(GetWorld()); It; ++It)
			{
				It->SetActorHiddenInGame(true);
			}
			// an open spot for the turnaround: 5 m round it clear of anything, floor under it
			const FVector Feet = H->GetActorLocation() - FVector(0.0f, 0.0f, H->GetSimpleCollisionHalfHeight());
			FCollisionQueryParams Q(SCENE_QUERY_STAT(OutfitSpot), false, H);
			TArray<AActor*> Carried;
			H->GetAttachedActors(Carried, true, true);
			Q.AddIgnoredActors(Carried);
			bool bFound = false;
			for (float Ring = 0.0f; Ring <= 4200.0f && !bFound; Ring += 600.0f)
			{
				for (int32 k = 0; k < (Ring > 0.0f ? 16 : 1) && !bFound; ++k)
				{
					const FVector At = Feet + FRotator(0.0f, GetControlRotation().Yaw + k * 22.5f, 0.0f).Vector() * Ring;
					FHitResult Floor;
					if (!GetWorld()->LineTraceSingleByChannel(Floor, At + FVector(0, 0, 300), At - FVector(0, 0, 400), ECC_Visibility, Q))
					{
						continue;
					}
					const FVector Mid = Floor.ImpactPoint;
					if (!GetWorld()->OverlapAnyTestByChannel(Mid + FVector(0, 0, 170), FQuat::Identity, ECC_Visibility, FCollisionShape::MakeBox(FVector(500.0f, 500.0f, 125.0f)), Q))
					{
						H->SetActorLocation(Mid + FVector(0, 0, H->GetSimpleCollisionHalfHeight() + 2.0f), false, nullptr, ETeleportType::TeleportPhysics);
						bFound = true;
					}
				}
			}
			// turned to the sun, a little off it (the front views lit from the front: against the light everything was black)
			for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
			{
				FVector ToSun = -It->GetActorForwardVector();
				ToSun.Z = 0.0f;
				if (ToSun.Normalize())
				{
					const FRotator Face(0.0f, ToSun.Rotation().Yaw - 30.0f, 0.0f);
					SetControlRotation(Face);
					H->SetActorRotation(Face);
				}
				break;
			}
			UE_LOG(LogShatteredOrbit, Display, TEXT("Outfit capture: %s"), bFound ? TEXT("open floor found") : TEXT("no open floor: where the player stands"));
		});
		struct FShot { float Yaw, Distance, Up, Fov; const TCHAR* Bone; FVector Offset; const TCHAR* Name; bool bBackToSun = false; };
		static const FShot Shots[] = {
			{ 0.0f, 420.0f, 10.0f, 52.0f, TEXT("hips"), FVector(0, 0, -6), TEXT("1_front") },
			{ 40.0f, 420.0f, 10.0f, 52.0f, TEXT("hips"), FVector(0, 0, -6), TEXT("2_quarter") },
			{ 90.0f, 420.0f, 10.0f, 52.0f, TEXT("hips"), FVector(0, 0, -6), TEXT("3_side") },
			{ 145.0f, 420.0f, 10.0f, 52.0f, TEXT("hips"), FVector(0, 0, -6), TEXT("4_back_quarter"), true },
			{ 180.0f, 420.0f, 10.0f, 52.0f, TEXT("hips"), FVector(0, 0, -6), TEXT("5_back"), true },
			{ 25.0f, 110.0f, 5.0f, 30.0f, TEXT("neck"), FVector(0, 0, -8), TEXT("6_collar") },
			{ 15.0f, 150.0f, 0.0f, 30.0f, TEXT("chest"), FVector(0, 0, -5), TEXT("7_chest") },
			{ 30.0f, 140.0f, -5.0f, 30.0f, TEXT("hips"), FVector(0, 0, 8), TEXT("8_belt") },
			{ 20.0f, 110.0f, 0.0f, 30.0f, TEXT("shin_L"), FVector(0, 0, 0), TEXT("9_knee") },
			{ 30.0f, 120.0f, 15.0f, 30.0f, TEXT("foot_L"), FVector(4, 0, 0), TEXT("10_boots") },
			{ 50.0f, 70.0f, 10.0f, 30.0f, TEXT("hand_L"), FVector(0, 0, 0), TEXT("11_glove") } };
		for (const FShot& S : Shots)
		{
			const FShot Shot1 = S;
			Act([=, this]()
			{
				// the body turned to the sun, or its back turned to it for the views from behind (lit as the sheet's
				// back view is: with the body facing the sun they were all shadow)
				ASOCharacter* H = Hero();
				for (TActorIterator<ADirectionalLight> It(GetWorld()); H && It; ++It)
				{
					FVector ToSun = -It->GetActorForwardVector();
					ToSun.Z = 0.0f;
					if (ToSun.Normalize())
					{
						const FRotator Face(0.0f, ToSun.Rotation().Yaw - 30.0f + (Shot1.bBackToSun ? 180.0f : 0.0f), 0.0f);
						SetControlRotation(Face);
						H->SetActorRotation(Face);
					}
					break;
				}
				Frame(Shot1.Yaw, Shot1.Distance, Shot1.Up, Shot1.Fov, Shot1.Bone, Shot1.Offset);
			});
			Snap(2.5f, FString::Printf(TEXT("of_%s"), Shot1.Name));
		}
		Do(0.5f, []() {});
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 37)
	{
		// The face up close in the range's daylight (files fc_<body>_<view>): the whole head from the front, both
		// three-quarters and the side, then the eye and brow: the skin, the brows drawn into its map, the lids and the
		// lashes as the game draws them (the armoury's stand-in is too small to judge them).
		auto Head = [this, Hero](float Yaw, float Distance, float Up, float Fov, float Side)
		{
			ASOCharacter* H = Hero();
			if (!H || !H->GetMesh())
			{
				return;
			}
			if (!CaptureCamera)
			{
				CaptureCamera = GetWorld()->SpawnActor<ACameraActor>();
			}
			const FVector Fwd = H->GetActorForwardVector(), Right = H->GetActorRightVector();
			const FVector Focus = H->GetMesh()->GetBoneLocation(TEXT("head")) + FVector(0.0f, 0.0f, 5.0f) + Fwd * 8.0f + Right * Side;
			const FRotator Around(0.0f, H->GetActorRotation().Yaw + Yaw, 0.0f);
			const FVector Eye = Focus + Around.Vector() * Distance + FVector(0.0f, 0.0f, Up);
			CaptureCamera->SetActorLocationAndRotation(Eye, (Focus - Eye).Rotation());
			if (ACameraActor* Cam = Cast<ACameraActor>(CaptureCamera))
			{
				Cam->GetCameraComponent()->SetFieldOfView(Fov);
				Cam->GetCameraComponent()->SetConstraintAspectRatio(false);
			}
			SetViewTarget(CaptureCamera);
		};
		for (const TCHAR* Body : { TEXT("male") })
		{
			const FString B = Body;
			Do(6.0f, [=, this]()
			{
				ConsoleCommand(TEXT("DisableAllScreenMessages"));
				View(ESOViewMode::ThirdPerson);
				if (USOInventoryComponent* Inv = SOFindInventory(this)) { Inv->SetBody(*B); }
				if (ASOCharacter* H = Hero()) { H->SetDisplayCarry(true); }      // (the gun low across the chest: the face clear)
			});
			struct FShot { float Yaw, Distance, Up, Fov, Side; const TCHAR* Name; };
			static const FShot Shots[] = {
				{ 0.0f, 90.0f, 2.0f, 22.0f, 0.0f, TEXT("1_front") }, { 35.0f, 90.0f, 2.0f, 22.0f, 0.0f, TEXT("2_quarter_left") },
				{ -35.0f, 90.0f, 2.0f, 22.0f, 0.0f, TEXT("3_quarter_right") }, { 90.0f, 90.0f, 2.0f, 22.0f, 0.0f, TEXT("4_side") },
				{ 20.0f, 40.0f, 1.0f, 18.0f, 3.2f, TEXT("5_eye") }, { 0.0f, 12.0f, 85.0f, 24.0f, 0.0f, TEXT("6_top") },
				{ 0.0f, 30.0f, 250.0f, 40.0f, 0.0f, TEXT("7_top_far") } };
			for (const FShot& S : Shots)
			{
				const FShot Shot1 = S;
				Act([=]() { Head(Shot1.Yaw, Shot1.Distance, Shot1.Up, Shot1.Fov, Shot1.Side); });
				// (the face's 4K maps stream in as the camera comes close)
				Snap(2.5f, FString::Printf(TEXT("fc_%s_%s"), Body, Shot1.Name));
			}
			// the head alive in the idle: four moments 0.8 s apart from the three-quarter view (it must not stand dead
			// still over a body that breathes: the owner's "chicken")
			Act([=]() { Head(35.0f, 110.0f, 2.0f, 24.0f, 0.0f); });
			for (int32 i = 1; i <= 4; ++i)
			{
				Snap(0.8f, FString::Printf(TEXT("fc_%s_idle_%d"), Body, i));
			}
		}
		Do(0.5f, []() {});
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 19)
	{
		// The armoury alone (files u*): the loadout as it opens, a card's quick look, a slot's arsenal (its grid, by family
		// and by origin, by rarity, as a list, a gun's details, the comparison held), the special, heavy and melee slots,
		// the armour, the inventory of collected items (everything, the consumables with one chosen, the relics, the
		// materials), back to the loadout. The profile is not saved meanwhile: one of every collected item is handed
		// out so that every card shows.
		auto Hud = [this]() { return Cast<ASOHUD>(GetHUD()); };
		auto Armoury = [Hud]() -> USOInventoryWidget* { ASOHUD* H = Hud(); return H ? H->GetInventoryWidget() : nullptr; };
		auto OpenSlot = [Armoury](const TCHAR* SlotKey) { if (USOInventoryWidget* A = Armoury()) { A->OpenSlot(SlotKey); } };
		auto Peek = [Armoury](const TCHAR* SlotKey) { if (USOInventoryWidget* A = Armoury()) { A->PeekSlot(SlotKey); } };
		auto Nav = [Armoury](int32 DX, int32 DY) { if (USOInventoryWidget* A = Armoury()) { A->MoveFocus(DX, DY); } };
		Do(5.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			if (USOInventoryComponent* Inv = SOFindInventory(this))
			{
				Inv->bPersist = false;
				if (const USOLootTables* Tables = USOLootLibrary::GetTables())
				{
					for (int32 i = 0; i < Tables->Goods.Num(); ++i)
					{
						Inv->AddGoods(Tables->Goods[i].Id, Tables->Goods[i].Stack > 1 ? 3 + i : 1, false);
					}
				}
				// the journal of a player half way through Meridian Fall: five ranks met, two named ones, the stages to
				// the hearts, a record to show
				for (const TCHAR* Key : { TEXT("met:remnant"), TEXT("met:stalker"), TEXT("met:veilborn"), TEXT("met:stalker_feral"), TEXT("met:bulwark"),
					TEXT("named:warden"), TEXT("named:remnant_captain") })
				{
					Inv->Learn(Key);
				}
				for (const TCHAR* Stage : { TEXT("verge"), TEXT("gatehouse"), TEXT("yard"), TEXT("alley"), TEXT("galleria"), TEXT("rotunda"), TEXT("warden"), TEXT("descent"), TEXT("hearts") })
				{
					Inv->Learn(SOJournal::StageKey(TEXT("meridian"), Stage));
				}
				const TPair<const TCHAR*, int32> Kills[] = { { TEXT("remnant"), 87 }, { TEXT("stalker"), 31 }, { TEXT("veilborn"), 12 }, { TEXT("stalker_feral"), 24 }, { TEXT("bulwark"), 3 } };
				int32 All = 0;
				for (const TPair<const TCHAR*, int32>& K : Kills)
				{
					Inv->Tally(SOJournal::KillTally(K.Key), K.Value);
					All += K.Value;
				}
				Inv->Tally(SOJournal::KillsTally(), All);
				Inv->Tally(SOJournal::NamedTally(), 2);
				Inv->Tally(SOJournal::DeathsTally(), 4);
				Inv->MarkJournalRead(TEXT("sarketh_levy"));
				Inv->MarkJournalRead(TEXT("sarketh_veteran"));
			}
			if (ASOHUD* H = Hud()) { H->ToggleInventory(); }
		});
		Snap(2.0f, TEXT("u1_loadout"));
		Snap(0.9f, TEXT("u1_loadout_2"));                                      // (the stand-in's idle: three moments)
		Snap(0.9f, TEXT("u1_loadout_3"));
		// a flick: the stand-in spins on its turntable, whole (no turn on the spot, the head with it)
		Act([=]() { if (USOInventoryWidget* A = Armoury()) { A->SpinStandIn(260.0f); } });
		Snap(0.25f, TEXT("u1_spin_1"));
		Snap(0.3f, TEXT("u1_spin_2"));
		Snap(0.3f, TEXT("u1_spin_3"));
		Act([=]() { Nav(0, 1); Nav(1, 0); Nav(0, 1); Nav(0, 1); });            // (the pad: the highlight over the armour's third card)
		Snap(0.6f, TEXT("u1b_pad_focus"));
		Act([=]() { Peek(TEXT("0")); });
		Snap(0.6f, TEXT("u2_quicklook"));
		Act([=]() { Peek(TEXT("feet")); });
		Snap(0.6f, TEXT("u2b_quicklook_armour"));
		Act([=]() { Peek(TEXT("")); OpenSlot(TEXT("0")); });
		Snap(1.2f, TEXT("u3_primary"));
		Act([=]() { if (USOInventoryWidget* A = Armoury()) { A->SetFilter(TEXT("family:automatic")); } });
		Snap(0.8f, TEXT("u3b_family"));
		Act([=]() { if (USOInventoryWidget* A = Armoury()) { A->SetFilter(TEXT("origin:nexus")); } });
		Snap(0.8f, TEXT("u3c_origin"));
		Act([=]() { if (USOInventoryWidget* A = Armoury()) { A->SetFilter(TEXT("")); A->SetSort(1); } });
		Snap(0.8f, TEXT("u3d_by_rarity"));
		Act([=]() { if (USOInventoryWidget* A = Armoury()) { A->SetListView(true); } });
		Snap(0.8f, TEXT("u3e_list"));
		Act([=]() { if (USOInventoryWidget* A = Armoury()) { A->SetListView(false); A->SetSort(0); A->MoveFocus(1, 0); } });
		Snap(0.8f, TEXT("u3f_next"));
		Act([=]() { if (USOInventoryWidget* A = Armoury()) { A->SetDetails(true); } });
		Snap(0.8f, TEXT("u3g_details"));
		Act([=]() { if (USOInventoryWidget* A = Armoury()) { A->SetDetails(false); A->SetCompare(true); } });
		Snap(0.8f, TEXT("u3h_compare"));
		Act([=]() { if (USOInventoryWidget* A = Armoury()) { A->SetCompare(false); } OpenSlot(TEXT("1")); });
		Snap(1.2f, TEXT("u3i_special"));
		Act([=]() { OpenSlot(TEXT("2")); });
		Snap(1.2f, TEXT("u4_heavy"));
		Act([=]() { OpenSlot(TEXT("melee")); });
		Snap(1.6f, TEXT("u5_melee"));
		Act([=]() { OpenSlot(TEXT("head")); });
		Snap(1.2f, TEXT("u6_head"));
		Act([=]() { OpenSlot(TEXT("goods")); });
		Snap(1.2f, TEXT("u9_inventory"));
		Act([=]() { if (USOInventoryWidget* A = Armoury()) { A->SetFilter(TEXT("kind:consumable")); A->ChooseItem(TEXT("goods:stim")); } });
		Snap(0.8f, TEXT("u9b_consumables"));
		Act([=]() { if (USOInventoryWidget* A = Armoury()) { A->SetFilter(TEXT("kind:relic")); } });
		Snap(0.8f, TEXT("u9c_relics"));
		Act([=]() { if (USOInventoryWidget* A = Armoury()) { A->SetFilter(TEXT("kind:material")); A->ChooseItem(TEXT("goods:void_crystal")); } });
		Snap(0.8f, TEXT("u9d_materials"));
		// the journal: the Sarketh (opens on the first page not read), a rank's page with its portrait, an operation's
		// page, the war, the service record
		auto Journal = [Armoury](const TCHAR* Section, const TCHAR* Page)
		{
			if (USOInventoryWidget* A = Armoury())
			{
				A->SetFilter(Section);
				if (*Page)
				{
					A->ChooseItem(Page);
				}
			}
		};
		Act([=]() { OpenSlot(TEXT("journal")); });
		Snap(1.4f, TEXT("u11a_journal"));
		Act([=]() { Journal(TEXT("section:sarketh"), TEXT("journal:sarketh_warden")); });
		Snap(0.8f, TEXT("u11b_journal_warden"));
		Act([=]() { Journal(TEXT("section:operations"), TEXT("journal:meridian_yard")); });
		Snap(0.8f, TEXT("u11c_journal_operation"));
		Act([=]() { Journal(TEXT("section:war"), TEXT("journal:war_turn")); });
		Snap(0.8f, TEXT("u11d_journal_war"));
		Act([=]() { Journal(TEXT("section:arsenal"), TEXT("journal:maker_institute")); });
		Snap(0.8f, TEXT("u11e_journal_makers"));
		Act([=]() { Journal(TEXT("section:record"), TEXT("journal:record_service")); });
		Snap(0.8f, TEXT("u11f_journal_record"));
		// the character builder: the body and its skin (head and shoulders), the hair, the eyes (a slider moved from the
		// keyboard), the jaw dragged far out, the ears from the side, a deep skin tone, everything back to the body's own
		auto Creator = [Armoury](const TCHAR* Group) { if (USOInventoryWidget* A = Armoury()) { A->SetCreatorGroup(Group); } };
		auto Control = [Armoury](ESOArmouryControl Kind, const TCHAR* Key) { if (USOInventoryWidget* A = Armoury()) { A->OnControl(Kind, Key); } };
		Act([=]() { OpenSlot(TEXT("character")); Creator(TEXT("body")); });
		Snap(1.6f, TEXT("u10a_creator_body"));
		Act([=]() { Creator(TEXT("hair")); });
		Snap(1.2f, TEXT("u10b_creator_hair"));
		Act([=]() { Creator(TEXT("eyes")); });
		Snap(1.4f, TEXT("u10c_creator_eyes"));
		Act([=]() { Nav(0, 1); for (int32 i = 0; i < 12; ++i) { Nav(1, 0); } });
		Snap(0.8f, TEXT("u10d_creator_eyes_moved"));
		Act([=]() { Creator(TEXT("jaw")); if (USOInventoryWidget* A = Armoury()) { A->OnSlider(TEXT("jaw"), 0.9f, true); A->OnSlider(TEXT("chin"), -0.6f, true); } });
		Snap(1.4f, TEXT("u10e_creator_jaw"));
		Act([=]() { Creator(TEXT("ears")); });
		Snap(1.6f, TEXT("u10f_creator_ears"));
		Act([=]() { Creator(TEXT("body")); Control(ESOArmouryControl::Swatch, TEXT("skin:6")); Control(ESOArmouryControl::Swatch, TEXT("hair:5")); });
		Snap(1.6f, TEXT("u10g_creator_tones"));
		Act([=]() { Control(ESOArmouryControl::Tool, TEXT("random")); Control(ESOArmouryControl::Tool, TEXT("random")); Creator(TEXT("nose")); });
		Snap(1.4f, TEXT("u10h_creator_random"));
		Act([=]() { Control(ESOArmouryControl::Tool, TEXT("resetall")); Control(ESOArmouryControl::Tool, TEXT("resetall")); });
		Snap(1.0f, TEXT("u10i_creator_reset"));
		// her body: its own sliders (her face was built apart: the groups and keys her morphs have), then back to his
		Act([=]() { Creator(TEXT("body")); Control(ESOArmouryControl::Choice, TEXT("body:female")); });
		Snap(2.0f, TEXT("u10j_creator_female"));
		Act([=]() { Creator(TEXT("eyes")); if (USOInventoryWidget* A = Armoury()) { A->OnSlider(TEXT("eye_size"), 0.7f, true); } });
		Snap(1.4f, TEXT("u10k_creator_female_eyes"));
		Act([=]() { Control(ESOArmouryControl::Tool, TEXT("resetall")); Control(ESOArmouryControl::Tool, TEXT("resetall")); Creator(TEXT("body"));
			Control(ESOArmouryControl::Choice, TEXT("body:male")); });
		Snap(1.6f, TEXT("u10l_creator_back_male"));
		Act([=]() { OpenSlot(TEXT("")); });
		Snap(1.2f, TEXT("u7_back"));
		// the player goes down with the armoury open: the stand-in is a picture and stays as it was
		Act([=]() { if (ASOCharacter* H = Hero()) { H->Die(nullptr); } });
		Snap(3.0f, TEXT("u8_player_down"));
	}
	if (Set == 21)
	{
		// Two players, the HOST's side (the map opened with ?listen; the other machine runs set 22): waits for the guest,
		// puts a creature in front of them, then says every two seconds what the SERVER knows about the guest.
		const TSharedRef<TWeakObjectPtr<ASOEnemy>> Victim = MakeShared<TWeakObjectPtr<ASOEnemy>>();
		auto Guest = [this]() -> ASOCharacter*
		{
			for (TActorIterator<ASOCharacter> It(GetWorld()); It; ++It)
			{
				if (*It != GetPawn() && It->IsPlayerControlled())
				{
					return *It;
				}
			}
			return nullptr;
		};
		Do(2.0f, [=, this]()
		{
			ASOCharacter* G = Guest();
			UE_LOG(LogShatteredOrbit, Display, TEXT("NetCheck host: net mode %d, guest in play, the server gave them kit %s"), static_cast<int32>(GetWorld()->GetNetMode()),
				G && G->GetAbilitySet() ? *G->GetAbilitySet()->KitId.ToString() : TEXT("NONE"));
			if (G)
			{
				UE_LOG(LogShatteredOrbit, Display, TEXT("NetCheck host: the guest's body has from what it wears: plating %.0f, mending %.0f, stride %.0f, ordnance %.0f, impact %.0f, focus %.0f"),
					G->GetAttribute(ESOAttribute::Plating), G->GetAttribute(ESOAttribute::Mending), G->GetAttribute(ESOAttribute::Stride), G->GetAttribute(ESOAttribute::Ordnance),
					G->GetAttribute(ESOAttribute::Impact), G->GetAttribute(ESOAttribute::Focus));
			}
			if (G)
			{
				const FVector Ahead = FRotator(0.0f, G->GetActorRotation().Yaw, 0.0f).Vector();
				FSOSpawnOptions Options;
				Options.bOnNav = false;
				*Victim = USOSpeciesLibrary::Spawn(GetWorld(), TEXT("stalker_feral"),
					G->GetActorLocation() + Ahead * 220.0f - FVector(0.0f, 0.0f, G->GetSimpleCollisionHalfHeight()), G->GetActorRotation().Yaw + 180.0f, Options);
				if (ASOEnemy* E = Victim->Get())
				{
					if (AController* Brain = E->GetController())
					{
						Brain->SetActorTickEnabled(false); // it stands there to be tested on
					}
				}
				UE_LOG(LogShatteredOrbit, Display, TEXT("NetCheck host: creature %s in front of the guest"), Victim->IsValid() ? TEXT("spawned") : TEXT("NOT spawned"));
			}
		}, [=]() { return Guest() != nullptr; });
		const TSharedRef<TWeakObjectPtr<ASOColossus>> Giant = MakeShared<TWeakObjectPtr<ASOColossus>>();
		for (int32 i = 0; i < 34; ++i)   // (longer than the guest's part: the host is the last to leave)
		{
			// a boss, once the guest is through with its own part: put down behind the guest, then a slam, the marks
			// that burst, and enough damage for its shield
			Do(0.02f, [=, this]()
			{
				ASOCharacter* G = Guest();
				ASOColossus* C = Giant->Get();
				if (!G)
				{
					return;
				}
				if (i == 13)
				{
					// in front of the guest, where the creature stood (open ground), facing them
					const FVector Ahead = FRotator(0.0f, G->GetActorRotation().Yaw, 0.0f).Vector();
					const float Half = GetDefault<ASOColossus>()->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
					FActorSpawnParameters P;
					P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
					C = GetWorld()->SpawnActor<ASOColossus>(G->GetActorLocation() + Ahead * 430.0f + FVector(0.0f, 0.0f, Half - G->GetSimpleCollisionHalfHeight() + 4.0f),
						(-Ahead).Rotation(), P);
					*Giant = C;
					if (AController* Brain = C ? C->GetController() : nullptr)
					{
						Brain->UnPossess();
						Brain->Destroy();
					}
					if (C)
					{
						C->SetAlert(true);
					}
					UE_LOG(LogShatteredOrbit, Display, TEXT("NetCheck host: boss %s in front of the guest, table %s"), C ? TEXT("spawned") : TEXT("NOT spawned"), C && C->GetBoss() ? TEXT("yes") : TEXT("NONE"));
				}
				else if (C && i == 14)
				{
					C->SetAbilityTarget(G);
					UE_LOG(LogShatteredOrbit, Display, TEXT("NetCheck host: boss slam %s (guest health %.0f + %.0f)"), C->ActivateSlot(ESOAbilitySlot::Class) ? TEXT("begun") : TEXT("REFUSED"), G->GetHealth(), G->GetShield());
				}
				else if (C && i == 16)
				{
					C->GrantAbilitySet(USOAbilitySet::Load(TEXT("colossus_choir")));
					C->SetAbilityTarget(G);
					UE_LOG(LogShatteredOrbit, Display, TEXT("NetCheck host: boss marks %s (guest health %.0f + %.0f)"), C->ActivateSlot(ESOAbilitySlot::Ultimate) ? TEXT("begun") : TEXT("REFUSED"), G->GetHealth(), G->GetShield());
				}
				else if (C && i == 18)
				{
					USOCombatStatics::ApplyDamage(GetPawn(), C, C->GetMaxHealth() * 0.4f, false);
				}
				else if (i == 21)
				{
					// a marksman far in front of the guest takes aim at them: its line of sight must show on their machine
					FSOSpeciesVariant Variant;
					Variant.Id = TEXT("veilborn_marksman");
					Variant.Species = TEXT("veilborn");
					Variant.Kit = TEXT("marksman");
					FSOSpawnOptions Options;
					Options.bOnNav = false;
					Options.Variant = &Variant;
					// (the boss stands in front of the guest: this one to their side)
					const FVector Ahead = FRotator(0.0f, G->GetActorRotation().Yaw + 90.0f, 0.0f).Vector();
					ASOEnemy* Marksman = USOSpeciesLibrary::Spawn(GetWorld(), TEXT("veilborn"),
						G->GetActorLocation() + Ahead * 2000.0f - FVector(0.0f, 0.0f, G->GetSimpleCollisionHalfHeight()), (-Ahead).Rotation().Yaw, Options);
					if (AController* Brain = Marksman ? Marksman->GetController() : nullptr)
					{
						Brain->UnPossess();
						Brain->Destroy();
					}
					if (Marksman)
					{
						Marksman->SetAbilityTarget(G);
						UE_LOG(LogShatteredOrbit, Display, TEXT("NetCheck host: marksman aim %s (guest health %.0f + %.0f)"), Marksman->ActivateSlot(ESOAbilitySlot::Class) ? TEXT("begun") : TEXT("REFUSED"),
							G->GetHealth(), G->GetShield());
						// and a round of its own passes close to the guest without hitting them
						FSOProjectile Round;
						Round.Origin = Round.Position = G->GetActorLocation() + Ahead * 600.0f + FVector::CrossProduct(FVector::UpVector, Ahead) * 85.0f;
						Round.Velocity = -Ahead * 60000.0f;
						Round.Gravity = 0.0f;
						Round.Damage = 5.0f;
						Round.Instigator = Marksman;
						GetWorld()->GetSubsystem<USOProjectileSubsystem>()->Fire(Round);
					}
				}
				else if (i == 23)
				{
					UE_LOG(LogShatteredOrbit, Display, TEXT("NetCheck host: after the marksman's shot the guest has %.0f + %.0f"), G->GetHealth(), G->GetShield());
				}
				if (C && i > 13)
				{
					UE_LOG(LogShatteredOrbit, Display, TEXT("NetCheck host: boss health %.0f of %.0f, phase %d, kit %s, immune %d, conduits %d | guest health %.0f + %.0f"), C->GetHealth(), C->GetMaxHealth(),
						C->BossPhase, C->GetAbilitySet() ? *C->GetAbilitySet()->KitId.ToString() : TEXT("NONE"), C->IsImmune() ? 1 : 0, C->GetConduits().Num(), G->GetHealth(), G->GetShield());
				}
			});
			Do(2.0f, [=, this]()
			{
				const ASOCharacter* G = Guest();
				const ASOEnemy* E = Victim->Get();
				if (!G)
				{
					UE_LOG(LogShatteredOrbit, Display, TEXT("NetCheck host: no guest"));
					return;
				}
				UE_LOG(LogShatteredOrbit, Display, TEXT("NetCheck host: guest aiming %d (spread x%.2f), braced %d, ultimate %.1f, health %.0f, shots fired %d, rounds in the gun %d | creature %s health %.0f of %.0f, staggered %d, slowed %d, dead %d"),
					G->IsAimingDownSights() ? 1 : 0, G->GetSpreadScale(), G->HasStatus(SOTags::Status_Guard) ? 1 : 0, G->GetUltimate(), G->GetHealth(),
					G->GetWeapon() ? G->GetWeapon()->GetShotsFired() : -1, G->GetWeapon() ? G->GetWeapon()->GetMag() : -1,
					E ? TEXT("there") : TEXT("gone"), E ? E->GetHealth() : 0.0f, E ? E->GetMaxHealth() : 0.0f,
					E && E->HasStatus(SOTags::Status_Stagger) ? 1 : 0, E && E->HasStatus(SOTags::Status_Slow) ? 1 : 0, E && E->IsDead() ? 1 : 0);
			});
		}
	}
	if (Set == 22)
	{
		// Two players, the GUEST's side: what a joined player's own machine has and can do.
		const TSharedRef<int32> Hits = MakeShared<int32>(0);
		auto Creature = [this, Hero]() -> ASOEnemy*
		{
			ASOCharacter* H = Hero();
			ASOEnemy* Best = nullptr;
			for (TActorIterator<ASOEnemy> It(GetWorld()); H && It; ++It)
			{
				if (!It->IsDead() && FVector::Dist(It->GetActorLocation(), H->GetActorLocation()) < 500.0f)
				{
					Best = *It;
				}
			}
			return Best;
		};
		auto Say = [=, this](const TCHAR* What)
		{
			const ASOCharacter* H = Hero();
			const ASOEnemy* E = Creature();
			int32 Charges[3] = {}, Max[3] = {};
			float Left = 0.0f, Cooldown = 0.0f;
			const ESOAbilitySlot Slots[3] = { ESOAbilitySlot::Grenade, ESOAbilitySlot::Melee, ESOAbilitySlot::Class };
			for (int32 i = 0; H && i < 3; ++i)
			{
				H->GetAbilityState(Slots[i], Charges[i], Max[i], Left, Cooldown);
			}
			UE_LOG(LogShatteredOrbit, Display, TEXT("NetCheck guest: %s | charges G %d/%d V %d/%d Q %d/%d, ultimate %.1f, braced %d, aiming %d, hit markers %d, cues from the server %d, shots shown here %d, rounds in the gun %d | creature %s health %.0f, staggered %d, slowed %d"),
				What, Charges[0], Max[0], Charges[1], Max[1], Charges[2], Max[2], H ? H->GetUltimate() : 0.0f, H && H->HasStatus(SOTags::Status_Guard) ? 1 : 0,
				H && H->IsAimingDownSights() ? 1 : 0, *Hits, ASOCueRelay::NumReceived, Weapon() ? Weapon()->GetShotsFired() : -1, Weapon() ? Weapon()->GetMag() : -1, E ? TEXT("seen") : TEXT("not seen (dead or gone)"), E ? E->GetHealth() : 0.0f,
				E && E->HasStatus(SOTags::Status_Stagger) ? 1 : 0, E && E->HasStatus(SOTags::Status_Slow) ? 1 : 0);
		};
		Do(2.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			ASOCharacter* H = Hero();
			UE_LOG(LogShatteredOrbit, Display, TEXT("NetCheck guest: net mode %d, own body %s, kit as replicated here %s"), static_cast<int32>(GetWorld()->GetNetMode()),
				H ? TEXT("yes") : TEXT("NO"), H && H->GetAbilitySet() ? *H->GetAbilitySet()->KitId.ToString() : TEXT("NONE"));
			if (H)
			{
				UE_LOG(LogShatteredOrbit, Display, TEXT("NetCheck guest: attributes as known here: plating %.0f, mending %.0f, stride %.0f, ordnance %.0f, impact %.0f, focus %.0f; top speed x%.3f"),
					H->GetAttribute(ESOAttribute::Plating), H->GetAttribute(ESOAttribute::Mending), H->GetAttribute(ESOAttribute::Stride), H->GetAttribute(ESOAttribute::Ordnance),
					H->GetAttribute(ESOAttribute::Impact), H->GetAttribute(ESOAttribute::Focus), H->GetAttributeScale(ESOAttribute::Stride));
			}
			if (H)
			{
				H->OnHitConfirmed.AddLambda([Hits](bool, bool) { ++*Hits; });
				View(ESOViewMode::FirstPerson);
			}
		}, [=]() { return Hero() != nullptr; });
		Do(1.0f, [=, this]()
		{
			if (const ASOEnemy* E = Creature())
			{
				const FVector To = E->GetActorLocation() - Hero()->GetActorLocation();
				SetControlRotation(FRotator(0.0f, To.Rotation().Yaw, 0.0f));
			}
			Say(TEXT("the creature the host put down has arrived"));
		}, [=]() { return Creature() != nullptr; });
		Act([=, this]() { if (ASOCharacter* H = Hero()) { H->HandleAimPressed(); } });
		Do(1.5f, [=]() { Say(TEXT("on the sights for 1.5 s")); });
		Act([=, this]() { if (ASOWeapon* W = Weapon()) { W->StartFire(); } });
		Do(1.0f, [=, this]()
		{
			if (ASOWeapon* W = Weapon())
			{
				W->StopFire();
			}
			if (ASOCharacter* H = Hero())
			{
				H->HandleAimReleased();
			}
			Say(TEXT("fired at it for 1 s"));
		});
		Snap(0.3f, TEXT("n1_guest_after_firing"));
		Act([=, this]()
		{
			const bool bUsed = Hero() && Hero()->ActivateSlot(ESOAbilitySlot::Class);
			UE_LOG(LogShatteredOrbit, Display, TEXT("NetCheck guest: brace %s"), bUsed ? TEXT("used") : TEXT("REFUSED"));
		});
		Do(0.6f, [=]() { Say(TEXT("0.6 s after the brace")); });
		Act([=, this]()
		{
			const bool bUsed = Hero() && Hero()->ActivateSlot(ESOAbilitySlot::Melee);
			UE_LOG(LogShatteredOrbit, Display, TEXT("NetCheck guest: strike %s"), bUsed ? TEXT("used") : TEXT("REFUSED"));
		});
		Do(0.8f, [=]() { Say(TEXT("0.8 s after the strike")); });
		Snap(0.1f, TEXT("n2_guest_after_strike"));
		Act([=, this]()
		{
			const bool bUsed = Hero() && Hero()->ActivateSlot(ESOAbilitySlot::Grenade);
			UE_LOG(LogShatteredOrbit, Display, TEXT("NetCheck guest: charge %s"), bUsed ? TEXT("thrown") : TEXT("REFUSED"));
		});
		Do(2.0f, [=]() { Say(TEXT("2 s after the throw")); });
		Do(9.0f, [=]() { Say(TEXT("9 s on (the strike's charge should be back)")); });
		// the host now puts a boss down behind this player and has it attack: what of that reaches this machine
		// (looked at twice a second, said when it changes)
		const TSharedRef<FString> Last = MakeShared<FString>();
		for (int32 i = 0; i < 70; ++i)
		{
			Do(0.5f, [=, this]()
			{
				const ASOColossus* C = nullptr;
				for (TActorIterator<ASOColossus> It(GetWorld()); It; ++It)
				{
					C = *It;
				}
				const ASOCharacter* H = Hero();
				const USOFxSubsystem* Fx = GetWorld()->GetSubsystem<USOFxSubsystem>();
				const FString Now = !C ? FString(TEXT("no boss here yet")) : FString::Printf(TEXT("boss here, table %s (%d phases), phase %d, kit %s, immune %d, reeling %d, health %.0f%% | warnings on the ground here %d | own health %.0f"),
					C->GetBoss() ? TEXT("yes") : TEXT("NONE"), C->GetBoss() ? C->GetBoss()->NumPhases() : 0, C->BossPhase,
					C->GetAbilitySet() ? *C->GetAbilitySet()->KitId.ToString() : TEXT("NONE"), C->IsImmune() ? 1 : 0, C->HasStatus(SOTags::Status_Stagger) ? 1 : 0,
					FMath::RoundToFloat(100.0f * C->GetHealth() / FMath::Max(C->GetMaxHealth(), 1.0f)), Fx ? Fx->GetNumWarnings() : -1,
					H ? FMath::RoundToFloat((H->GetHealth() + H->GetShield()) / 10.0f) * 10.0f : -1.0f)
					+ FString::Printf(TEXT(" | aim lines here %d, under fire %d"), Fx ? Fx->GetNumAimLines() : -1, H && H->HasStatus(SOTags::Status_Suppressed) ? 1 : 0);
				if (Now != *Last)
				{
					*Last = Now;
					UE_LOG(LogShatteredOrbit, Display, TEXT("NetCheck guest: %s (cues from the server %d)"), *Now, ASOCueRelay::NumReceived);
				}
			});
		}
	}
	if (Set == 20)
	{
		// The kit in the real game (files w*): a real controller and player state, the kit from the data, the ability's
		// cell on the HUD, a strike on a creature put in front of the player, the cell recharging. Logs what it did.
		const TSharedRef<TWeakObjectPtr<ASOEnemy>> Victim = MakeShared<TWeakObjectPtr<ASOEnemy>>();
		Do(6.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			ASOCharacter* H = Hero();
			if (!H)
			{
				return;
			}
			View(ESOViewMode::FirstPerson);
			const FVector Ahead = FRotator(0.0f, GetControlRotation().Yaw, 0.0f).Vector();
			const FVector Feet = H->GetActorLocation() + Ahead * 200.0f - FVector(0.0f, 0.0f, H->GetSimpleCollisionHalfHeight());
			FSOSpawnOptions Options;
			Options.bOnNav = false;
			*Victim = USOSpeciesLibrary::Spawn(GetWorld(), TEXT("stalker_feral"), Feet, GetControlRotation().Yaw + 180.0f, Options);
			UE_LOG(LogShatteredOrbit, Display, TEXT("Kit check: kit %s, creature %s"),
				H->GetAbilitySet() ? *H->GetAbilitySet()->KitId.ToString() : TEXT("NONE"), Victim->IsValid() ? TEXT("spawned") : TEXT("NOT spawned"));
		});
		Snap(0.6f, TEXT("w1_ability_ready"));
		Act([=, this]()
		{
			ASOCharacter* H = Hero();
			ASOEnemy* E = Victim->Get();
			if (!H || !E)
			{
				return;
			}
			const float Before = E->GetHealth();
			const bool bUsed = H->ActivateSlot(ESOAbilitySlot::Melee);
			int32 Charges = 0, Max = 0;
			float Left = 0.0f, Cooldown = 0.0f;
			H->GetAbilityState(ESOAbilitySlot::Melee, Charges, Max, Left, Cooldown);
			UE_LOG(LogShatteredOrbit, Display, TEXT("Kit check: strike %s, creature %.0f -> %.0f of %.0f, staggered %d, dead %d, charges %d/%d, back in %.1f s, ultimate %.1f"),
				bUsed ? TEXT("used") : TEXT("REFUSED"), Before, E->GetHealth(), E->GetMaxHealth(), E->HasStatus(SOTags::Status_Stagger) ? 1 : 0, E->IsDead() ? 1 : 0,
				Charges, Max, Left, H->GetUltimate());
		});
		Snap(0.22f, TEXT("w2_ability_used"));   // just after the blow lands (the strike has a wind-up)
		Act([=, this]()
		{
			if (ASOEnemy* E = Victim->Get())
			{
				UE_LOG(LogShatteredOrbit, Display, TEXT("Kit check: after the strike landed the creature has %.0f of %.0f, dead %d"), E->GetHealth(), E->GetMaxHealth(), E->IsDead() ? 1 : 0);
			}
		});
		Snap(4.0f, TEXT("w3_ability_recharging"));
		// the rest of the kit: the brace, the thrown charge and its burst, the slam
		Act([=, this]()
		{
			if (ASOCharacter* H = Hero())
			{
				const bool bBrace = H->ActivateSlot(ESOAbilitySlot::Class);
				const bool bThrown = H->ActivateSlot(ESOAbilitySlot::Grenade);
				UE_LOG(LogShatteredOrbit, Display, TEXT("Kit check: brace %s (guarded %d), charge %s"), bBrace ? TEXT("used") : TEXT("REFUSED"),
					H->HasStatus(SOTags::Status_Guard) ? 1 : 0, bThrown ? TEXT("thrown") : TEXT("REFUSED"));
			}
		});
		Snap(0.45f, TEXT("w4_charge_in_flight"));
		Snap(0.75f, TEXT("w5_charge_burst"));
		Act([=, this]()
		{
			if (ASOCharacter* H = Hero())
			{
				const bool bEarly = H->ActivateSlot(ESOAbilitySlot::Ultimate);
				H->AddUltimate(100.0f);
				const bool bSlam = H->ActivateSlot(ESOAbilitySlot::Ultimate);
				UE_LOG(LogShatteredOrbit, Display, TEXT("Kit check: slam before the charge %s, with it %s, charge left %.1f"),
					bEarly ? TEXT("USED (wrong)") : TEXT("refused"), bSlam ? TEXT("used") : TEXT("REFUSED"), H->GetUltimate());
			}
		});
		Snap(0.46f, TEXT("w6_slam"));   // just after it lands (the slam has a wind-up)
		// from outside: the body's own clips (it stands still, so they play)
		Do(1.6f, [=, this]()
		{
			View(ESOViewMode::ThirdPerson);
			if (ASOCharacter* H = Hero())
			{
				H->AddUltimate(100.0f);
				H->ActivateSlot(ESOAbilitySlot::Ultimate);
			}
		});
		Snap(0.2f, TEXT("w7_slam_rising"));
		Snap(0.2f, TEXT("w8_slam_landed"));
		Do(1.2f, [=, this]() { if (ASOCharacter* H = Hero()) { H->ActivateSlot(ESOAbilitySlot::Grenade); } });
		Snap(0.14f, TEXT("w9_throw_drawn_back"));
		Snap(0.1f, TEXT("w10_throw_released"));
	}
	if (Set == 35)
	{
		// Hand to hand (files me_<view>_<moment>): the fists up, the light chain (jab, cross, hook) and the heavy blow,
		// each at the moment it lands, from the eye and from a camera off the player's right front.
		auto Beside = [this, Hero](bool bOn)
		{
			ASOCharacter* H = Hero();
			if (!bOn || !H)
			{
				SetViewTarget(H);
				return;
			}
			if (!CaptureCamera)
			{
				CaptureCamera = GetWorld()->SpawnActor<ACameraActor>();
			}
			CaptureCamera->AttachToActor(H, FAttachmentTransformRules::KeepRelativeTransform);
			const FVector Rel(210.0f, 170.0f, 40.0f), Look(20.0f, 0.0f, 30.0f);
			CaptureCamera->SetActorRelativeLocation(Rel);
			CaptureCamera->SetActorRelativeRotation((Look - Rel).Rotation());
			SetViewTarget(CaptureCamera);
		};
		Do(6.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			Look(0.0f);
			SetControlRotation(GetControlRotation() + FRotator(0.0f, 180.0f, 0.0f));
		});
		for (int32 Pass = 0; Pass < 4; ++Pass)
		{
			// passes 0 / 1 the fists, 2 / 3 the blade (given for the pictures)
			const bool bBlade = Pass >= 2;
			const TCHAR* V = (Pass % 2) == 0 ? (bBlade ? TEXT("bfp") : TEXT("fp")) : (bBlade ? TEXT("bside") : TEXT("side"));
			Act([=, this]()
			{
				View((Pass % 2) == 0 ? ESOViewMode::FirstPerson : ESOViewMode::ThirdPerson);
				Beside((Pass % 2) == 1);
				if (ASOCharacter* H = Hero())
				{
					if (bBlade && H->GetInventory())
					{
						H->GetInventory()->AddBlade(TEXT("skr_blade"));
					}
					H->SetFists(true);
					H->SetMeleeStyle(bBlade ? FName(TEXT("skr_blade")) : FName(TEXT("fists")));
				}
			});
			Do(1.2f, []() {});
			Snap(0.0f, *FString::Printf(TEXT("me_%s_0_guard"), V));
			const TCHAR* Names[] = { TEXT("1_jab"), TEXT("2_cross"), TEXT("3_hook") };
			const float Lands[] = { bBlade ? 0.17f : 0.08f, bBlade ? 0.16f : 0.13f, bBlade ? 0.20f : 0.17f };
			for (int32 i = 0; i < 3; ++i)
			{
				Act([=, this]() { if (ASOCharacter* H = Hero()) { H->MeleeStrike(false); } });
				Snap(Lands[i], *FString::Printf(TEXT("me_%s_%s"), V, Names[i]));
				Do(0.3f, []() {});
			}
			Do(1.0f, []() {});
			Act([=, this]() { if (ASOCharacter* H = Hero()) { H->MeleeStrike(true); } });
			Snap(0.3f, *FString::Printf(TEXT("me_%s_4_heavy_windup"), V));
			Snap(0.17f, *FString::Printf(TEXT("me_%s_5_heavy_lands"), V));
			Do(1.5f, []() {});
			// the named moves: light, light, heavy (the finisher); light crouched (the sweep); the guard held
			Act([=, this]() { if (ASOCharacter* H = Hero()) { H->MeleeStrike(false); } });
			Do(0.42f, [=, this]() { if (ASOCharacter* H = Hero()) { H->MeleeStrike(false); } });
			Do(0.5f, [=, this]() { if (ASOCharacter* H = Hero()) { H->MeleeStrike(true); } });
			Snap(0.2f, *FString::Printf(TEXT("me_%s_6_finisher"), V));
			Do(1.0f, [=, this]() { if (ASOCharacter* H = Hero()) { H->Crouch(); } });
			Do(0.4f, [=, this]() { if (ASOCharacter* H = Hero()) { H->MeleeStrike(false); } });
			Snap(0.18f, *FString::Printf(TEXT("me_%s_7_sweep"), V));
			Do(0.8f, [=, this]() { if (ASOCharacter* H = Hero()) { H->UnCrouch(); H->SetBlocking(true); } });
			Snap(0.4f, *FString::Printf(TEXT("me_%s_8_guard"), V));
			Act([=, this]() { if (ASOCharacter* H = Hero()) { H->SetBlocking(false); } });
			Do(0.6f, []() {});
		}
		Act([=, this]() { Beside(false); if (ASOCharacter* H = Hero()) { H->SetFists(false); } });
		Do(0.5f, []() {});
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 34)
	{
		// The light guns' reloads (files lr_<gun>_<view>_<n>): six moments through one reload, from the eye and from a
		// camera beside the player, looking at the gun's left flank. -SOGuns=<archetype>[,...] (one of each kind by default).
		FString List = TEXT("smg,hmg,shotgun");
		FParse::Value(FCommandLine::Get(), TEXT("SOGuns="), List, false);
		TArray<FString> Guns;
		List.ParseIntoArray(Guns, TEXT(","));
		// -SOReloadTurn: the player turns 30 degrees between one moment and the next, so the pictures show whether the
		// reload's effect stays ON the gun (held to it) or hangs in the air where the reload began
		const bool bTurn = FParse::Param(FCommandLine::Get(), TEXT("SOReloadTurn"));
		auto Progress = [Weapon](float F) { return [Weapon, F]() { const ASOWeapon* W = Weapon(); return W && W->IsReloading() && W->GetReloadProgress() > F; }; };
		auto Beside = [this, Hero](bool bOn)
		{
			ASOCharacter* H = Hero();
			if (!bOn || !H)
			{
				SetViewTarget(H);
				return;
			}
			if (!CaptureCamera)
			{
				CaptureCamera = GetWorld()->SpawnActor<ACameraActor>();
			}
			CaptureCamera->AttachToActor(H, FAttachmentTransformRules::KeepRelativeTransform);
			const FVector Rel(95.0f, -75.0f, 70.0f), Look(25.0f, 5.0f, 45.0f);
			CaptureCamera->SetActorRelativeLocation(Rel);
			CaptureCamera->SetActorRelativeRotation((Look - Rel).Rotation());
			SetViewTarget(CaptureCamera);
		};
		Do(6.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			Look(0.0f);
			SetControlRotation(GetControlRotation() + FRotator(0.0f, 180.0f, 0.0f));
			if (ASOHUD* Hud = Cast<ASOHUD>(GetHUD()))
			{
				Hud->bShowHUD = false;
			}
		});
		const float Moments[] = { 0.12f, 0.2f, 0.32f, 0.45f, 0.62f, 0.8f };
		for (const FString& Gun : Guns)
		{
			for (int32 Pass = 0; Pass < 3; ++Pass)
			{
				const TCHAR* V = Pass == 0 ? TEXT("first") : (Pass == 1 ? TEXT("side") : TEXT("close"));
				Act([=, this]()
				{
					View(Pass == 0 ? ESOViewMode::FirstPerson : ESOViewMode::ThirdPerson);
					Beside(Pass >= 1);
					if (ASOCharacter* H = Hero())
					{
						FRandomStream Rng(FCrc::StrCrc32(*Gun));
						FSOWeaponInstance W = USOLootLibrary::MakeWeapon(FName(*Gun), 2, 20, Rng);
						W.Sight = TEXT("default");
						H->EquipInstance(W);
					}
				});
				Do(1.5f, [=]() { EmptyReload(); });
				for (int32 i = 0; i < UE_ARRAY_COUNT(Moments); ++i)
				{
					auto Ready = Progress(Moments[i]);
					if (bTurn)
					{
						Act([this]() { SetControlRotation(GetControlRotation() + FRotator(0.0f, 30.0f, 0.0f)); });
					}
					Snap(0.0f, *FString::Printf(TEXT("lr_%s_%s_%d"), *Gun, V, i), [=, this]()
					{
						if (!Ready())
						{
							return false;
						}
						const ASOWeapon* W = Weapon();
						const USOGunRigComponent* Rig = W ? W->GetRig() : nullptr;
						if (Pass == 2 && Rig && CaptureCamera)
						{
							// from the gun's left, a little ahead, above and behind its middle
							const FTransform T = Rig->GetComponentTransform();
							const FVector At = T.TransformPosition(FVector(10.0f, 0.0f, 2.0f));
							const FVector Eye = T.TransformPosition(FVector(22.0f, -55.0f, 22.0f));
							CaptureCamera->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
							CaptureCamera->SetActorLocationAndRotation(Eye, (At - Eye).Rotation());
						}
						return true;
					});
				}
				Do(3.0f, []() {});
			}
		}
		Act([=, this]() { Beside(false); });
		Do(0.5f, []() {});
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 52)
	{
		// The inspect (files in_<gun>_<view>_<n>; ASOWeapon::StartInspect, the owner, 2026-11-24: "its satisfying
		// animations"): seven moments through one look at the gun, from the eyes and from a camera beside the player
		// looking at the gun's left flank. -SOGuns=<archetype>[,...] (one of each manual of arms by default).
		FString List = TEXT("rifle,pistol,revolver,auto,sniper");
		FParse::Value(FCommandLine::Get(), TEXT("SOGuns="), List, false);
		TArray<FString> Guns;
		List.ParseIntoArray(Guns, TEXT(","));
		auto Progress = [Weapon](float F) { return [Weapon, F]() { const ASOWeapon* W = Weapon(); return W && W->IsInspecting() && W->GetReloadProgress() > F; }; };
		auto Beside = [this, Hero](bool bOn)
		{
			ASOCharacter* H = Hero();
			if (!bOn || !H)
			{
				SetViewTarget(H);
				return;
			}
			if (!CaptureCamera)
			{
				CaptureCamera = GetWorld()->SpawnActor<ACameraActor>();
			}
			CaptureCamera->AttachToActor(H, FAttachmentTransformRules::KeepRelativeTransform);
			const FVector Rel(95.0f, -75.0f, 70.0f), At(25.0f, 5.0f, 45.0f);
			CaptureCamera->SetActorRelativeLocation(Rel);
			CaptureCamera->SetActorRelativeRotation((At - Rel).Rotation());
			SetViewTarget(CaptureCamera);
		};
		Do(6.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			Look(0.0f);
			SetControlRotation(GetControlRotation() + FRotator(0.0f, 180.0f, 0.0f));
			if (ASOHUD* Hud = Cast<ASOHUD>(GetHUD()))
			{
				Hud->bShowHUD = false;
			}
		});
		// (slowed, so a picture's frame costs the inspect little: at full speed a moment came a fifth of a second late)
		TArray<float> Moments = { 0.07f, 0.17f, 0.29f, 0.41f, 0.53f, 0.65f, 0.78f, 0.92f };
		// (-SOInspectMoments=<n>: that many moments, evenly through the inspect: for the moves between two looks)
		if (int32 Count = 0; FParse::Value(FCommandLine::Get(), TEXT("SOInspectMoments="), Count) && Count >= 2)
		{
			Moments.Reset();
			for (int32 i = 0; i < Count; ++i)
			{
				Moments.Add(0.04f + 0.92f * i / (Count - 1));
			}
		}
		float InspectSlow = 0.25f;
		FParse::Value(FCommandLine::Get(), TEXT("SOInspectSlow="), InspectSlow);
		InspectSlow = FMath::Clamp(InspectSlow, 0.02f, 1.0f);
		for (const FString& Gun : Guns)
		{
			for (int32 Pass = 0; Pass < 2; ++Pass)
			{
				const TCHAR* V = Pass == 0 ? TEXT("first") : TEXT("side");
				Act([=, this]()
				{
					View(Pass == 0 ? ESOViewMode::FirstPerson : ESOViewMode::ThirdPerson);
					Beside(Pass == 1);
					if (ASOCharacter* H = Hero())
					{
						FRandomStream Rng(FCrc::StrCrc32(*Gun));
						FSOWeaponInstance W = USOLootLibrary::MakeWeapon(FName(*Gun), 2, 20, Rng);
						W.Sight = TEXT("default");
						H->EquipInstance(W);
					}
				});
				Do(1.5f, [=, this]()
				{
					if (ASOWeapon* W = Weapon())
					{
						W->StartInspect();
					}
					UGameplayStatics::SetGlobalTimeDilation(this, InspectSlow);
				});
				for (int32 i = 0; i < Moments.Num(); ++i)
				{
					auto Ready = Progress(Moments[i]);
					Snap(0.0f, *FString::Printf(TEXT("in_%s_%s_%d"), *Gun, V, i), [=]() { return Ready(); });
				}
				Act([=, this]() { UGameplayStatics::SetGlobalTimeDilation(this, 1.0f); });
				Do(2.0f, []() {});
			}
		}
		Act([=, this]() { Beside(false); });
		Do(0.5f, []() {});
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 33)
	{
		// A light gun fired ON THE MOVE (files mf_<gun>_*), slowed to a tenth: strafing and walking forward, from
		// the eye and over the shoulder. Do the bolts leave the barrel? -SOGuns=<archetype> (the light auto rifle).
		FString Arch = TEXT("auto");
		FParse::Value(FCommandLine::Get(), TEXT("SOGuns="), Arch, false);
		auto Dilate = [this](float Rate) { UGameplayStatics::SetGlobalTimeDilation(this, Rate); };
		TSharedRef<FTransform> Start = MakeShared<FTransform>();
		Do(6.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			Look(0.0f);
			SetControlRotation(GetControlRotation() + FRotator(0.0f, 180.0f, 0.0f));
			if (ASOCharacter* H = Hero())
			{
				*Start = H->GetActorTransform();
				FRandomStream Rng(FCrc::StrCrc32(*Arch));
				FSOWeaponInstance W = USOLootLibrary::MakeWeapon(FName(*Arch), 2, 20, Rng);
				W.Sight = TEXT("default");
				H->EquipInstance(W);
			}
		});
		// a camera riding beside the player (ahead and to the right, looking back at the gun): the muzzle and the bolt
		// leaving it in one picture, however the player moves
		auto Ride = [this, Hero](bool bOn)
		{
			ASOCharacter* H = Hero();
			if (!bOn || !H)
			{
				SetViewTarget(H);
				return;
			}
			if (!CaptureCamera)
			{
				CaptureCamera = GetWorld()->SpawnActor<ACameraActor>();
			}
			CaptureCamera->AttachToActor(H, FAttachmentTransformRules::KeepRelativeTransform);
			const FVector Rel(170.0f, 230.0f, 70.0f), Look(40.0f, 10.0f, 55.0f);
			CaptureCamera->SetActorRelativeLocation(Rel);
			CaptureCamera->SetActorRelativeRotation((Look - Rel).Rotation());
			SetViewTarget(CaptureCamera);
		};
		for (int32 Pass = 0; Pass < 3; ++Pass)
		{
			const ESOViewMode Mode = Pass == 1 ? ESOViewMode::FirstPerson : ESOViewMode::ThirdPerson;
			const bool bSide = Pass == 2;
			const TCHAR* V = bSide ? TEXT("side") : (Mode == ESOViewMode::ThirdPerson ? TEXT("third") : TEXT("first"));
			for (int32 Way = 0; Way < 3; ++Way)
			{
				const FVector2D Move = Way == 0 ? FVector2D(0.0f, 0.0f) : (Way == 1 ? FVector2D(1.0f, 0.0f) : FVector2D(0.0f, 1.0f));
				const TCHAR* W = Way == 0 ? TEXT("still") : (Way == 1 ? TEXT("strafe") : TEXT("forward"));
				Act([=, this]()
				{
					View(Mode);
					Ride(bSide);
					if (ASOCharacter* H = Hero())
					{
						H->TeleportTo(Start->GetLocation(), Start->Rotator());
						H->GetCharacterMovement()->StopMovementImmediately();
					}
				});
				Act([=, this]() { CaptureMove = Move; });
				Do(1.0f, [=]() { Fire(true); });
				Do(0.25f, [=]() { Dilate(0.08f); });
				Snap(0.012f, *FString::Printf(TEXT("mf_%s_%s_%s_a"), *Arch, V, W));
				Snap(0.004f, *FString::Printf(TEXT("mf_%s_%s_%s_b"), *Arch, V, W));
				Snap(0.004f, *FString::Printf(TEXT("mf_%s_%s_%s_c"), *Arch, V, W));
				Snap(0.004f, *FString::Printf(TEXT("mf_%s_%s_%s_d"), *Arch, V, W));
				Act([=, this]() { Dilate(1.0f); Fire(false); CaptureMove = FVector2D::ZeroVector; });
			}
		}
		Do(0.5f, []() {});
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 32)
	{
		// Where the gun sits in first person (files vm_<gun>_hip / _sprint): standing, looking level, then sprinting
		// forward. -SOGuns=<archetype>[,<archetype>...] (the rifle, the SMG and the pistol by default).
		FString List = TEXT("rifle,smg,pistol");
		FParse::Value(FCommandLine::Get(), TEXT("SOGuns="), List, false);
		TArray<FString> Guns;
		List.ParseIntoArray(Guns, TEXT(","));
		TSharedRef<FTransform> Start = MakeShared<FTransform>();
		Do(6.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			View(ESOViewMode::FirstPerson);
			Look(0.0f);
			SetControlRotation(GetControlRotation() + FRotator(0.0f, 180.0f, 0.0f));   // (away from the range's crates)
			if (ASOCharacter* H = Hero())
			{
				*Start = H->GetActorTransform();
			}
		});
		for (const FString& Gun : Guns)
		{
			Act([=, this]()
			{
				if (ASOCharacter* H = Hero())
				{
					FRandomStream Rng(FCrc::StrCrc32(*Gun));
					FSOWeaponInstance W = USOLootLibrary::MakeWeapon(FName(*Gun), 2, 20, Rng);
					W.Sight = TEXT("default");
					H->EquipInstance(W);
				}
			});
			Snap(1.8f, *FString::Printf(TEXT("vm_%s_hip"), *Gun));
			Act([=, this]()
			{
				const ASOCharacter* H = Hero();
				const USOGunRigComponent* Rig = H && H->GetWeapon() ? H->GetWeapon()->GetRig() : nullptr;
				if (Rig && Rig->IsBuilt())
				{
					const FBox B = Rig->GetRigBounds();
					UE_LOG(LogTemp, Display, TEXT("Viewmodel %s: %.1f cm long, %.1f wide, %.1f high"), *Gun, B.Max.X - B.Min.X, B.Max.Y - B.Min.Y, B.Max.Z - B.Min.Z);
				}
			});
			Act([=, this]() { if (ASOCharacter* H = Hero()) { H->HandleSprintPressed(); } CaptureMove = FVector2D(0.0f, 1.0f); });
			Snap(0.75f, *FString::Printf(TEXT("vm_%s_sprint"), *Gun));
			Act([=, this]()
			{
				CaptureMove = FVector2D::ZeroVector;
				if (ASOCharacter* H = Hero())
				{
					H->HandleSprintReleased();
					H->TeleportTo(Start->GetLocation(), Start->Rotator());
					H->GetCharacterMovement()->StopMovementImmediately();
				}
			});
		}
		Do(0.5f, []() {});
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 36)
	{
		// The HOLD over time (the owner, 2026-11-16: "the player hand keeps moving and feels like the player is not
		// properly gripping the guns"): every frame, once everything has moved, each hand's bone in its gun's own frame,
		// through idle, a walk, a strafe, turning, a sprint, aiming, aiming on the move and while turning, and firing;
		// first person, then third. A hand that holds stays put in the gun's frame: "spread" is how far it wanders (cm),
		// "step" its largest jump in one frame, "turn" how far it rolls (degrees); the elbow's bend shows a straight arm
		// (180: it cannot reach). Logged as HOLDDRIFT lines, with the fit's own report (HOLDFIT) at rest in each view.
		// -SOGuns=<archetype> (the rifle by default).
		FString Arch = TEXT("rifle");
		FParse::Value(FCommandLine::Get(), TEXT("SOGuns="), Arch, false);
		// (what was RENDERED: a body's new pose is swapped in only as the frame goes to the renderer, after the last actor
		// has ticked, so the gun is taken as the frame ends and the hands at the start of the next, before anything moves)
		struct FDrift
		{
			struct FSample { FVector Pos; FQuat Rot; float Elbow; FVector Behind; };
			FString Phase;
			float Yaw = 0.0f;
			TMap<FString, TArray<FSample>> Samples;
			TArray<FString> Order;
			FDelegateHandle Handle;
			FDelegateHandle PreHandle;
			bool bPending = false;
			bool bPendingFirst = false;
			FString PendingPhase;
			FTransform PendingRig;
			FTransform LastRig;
			bool bLastRig = false;
		};
		const TSharedRef<FDrift> Drift = MakeShared<FDrift>();
		const TWeakObjectPtr<ASOPlayerController> Self(this);
		Drift->Handle = FWorldDelegates::OnWorldPostActorTick.AddLambda([Self, Drift](UWorld* World, ELevelTick, float Dt)
		{
			ASOPlayerController* PC = Self.Get();
			if (!PC || World != PC->GetWorld() || Drift->Phase.IsEmpty())
			{
				return;
			}
			ASOCharacter* H = Cast<ASOCharacter>(PC->GetPawn());
			const ASOWeapon* W = H ? H->GetWeapon() : nullptr;
			if (!W)
			{
				return;
			}
			if (Drift->Yaw != 0.0f)
			{
				PC->SetControlRotation(PC->GetControlRotation() + FRotator(0.0f, Drift->Yaw * Dt, 0.0f));
			}
			const bool bFirst = H->GetViewMode() == ESOViewMode::FirstPerson;
			if (const USOGunRigComponent* Rig = bFirst ? W->GetRig() : W->GetRig())
			{
				Drift->LastRig = Drift->bPending || Drift->bLastRig ? Drift->PendingRig : Rig->GetComponentTransform();
				Drift->bLastRig = true;
				Drift->PendingRig = Rig->GetComponentTransform();
				Drift->bPendingFirst = bFirst;
				Drift->PendingPhase = Drift->Phase;
				Drift->bPending = true;
			}
		});
		Drift->PreHandle = FWorldDelegates::OnWorldPreActorTick.AddLambda([Self, Drift](UWorld* World, ELevelTick, float)
		{
			ASOPlayerController* PC = Self.Get();
			if (!PC || World != PC->GetWorld() || !Drift->bPending)
			{
				return;
			}
			Drift->bPending = false;
			ASOCharacter* H = Cast<ASOCharacter>(PC->GetPawn());
			const bool bFirst = Drift->bPendingFirst;
			const USkeletalMeshComponent* Body = H ? (bFirst ? H->GetMesh() : H->GetMesh()) : nullptr;
			if (!Body)
			{
				return;
			}
			const FTransform RigT = Drift->PendingRig;
			for (const TCHAR* S : { TEXT("R"), TEXT("L") })
			{
				const int32 HandIndex = Body->GetBoneIndex(FName(*FString::Printf(TEXT("hand_%s"), S)));
				if (HandIndex == INDEX_NONE)
				{
					continue;
				}
				const FTransform Hand = Body->GetBoneTransform(HandIndex);
				const FVector Sh = Body->GetBoneLocation(FName(*FString::Printf(TEXT("upperarm_%s"), S)));
				const FVector El = Body->GetBoneLocation(FName(*FString::Printf(TEXT("forearm_%s"), S)));
				const double Cos = FVector::DotProduct((Sh - El).GetSafeNormal(), (Hand.GetLocation() - El).GetSafeNormal());
				const float Elbow = static_cast<float>(FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Cos, -1.0, 1.0))));
				const FTransform Rel = Hand.GetRelativeTransform(RigT);
				const FString Key = FString::Printf(TEXT("%s %-8s %s"), bFirst ? TEXT("FP") : TEXT("TP"), *Drift->PendingPhase, S);
				if (!Drift->Samples.Contains(Key))
				{
					Drift->Order.Add(Key);
				}
				Drift->Samples.FindOrAdd(Key).Add({ Rel.GetLocation(), Rel.GetRotation(), Elbow, Hand.GetRelativeTransform(Drift->LastRig).GetLocation() });
			}
		});
		auto Report = [Drift]()
		{
			for (const FString& Key : Drift->Order)
			{
				const TArray<FDrift::FSample>& A = Drift->Samples[Key];
				if (A.Num() < 2)
				{
					continue;
				}
				FVector Mean = FVector::ZeroVector;
				for (const FDrift::FSample& S : A)
				{
					Mean += S.Pos;
				}
				Mean /= A.Num();
				float Spread = 0.0f, Step = 0.0f, Turn = 0.0f, ElbowLo = 180.0f, ElbowHi = 0.0f, Lag = 0.0f;
				FVector BehindMean = FVector::ZeroVector;
				for (const FDrift::FSample& S : A)
				{
					BehindMean += S.Behind;
				}
				BehindMean /= A.Num();
				for (int32 i = 0; i < A.Num(); ++i)
				{
					Lag = FMath::Max(Lag, static_cast<float>(FVector::Dist(A[i].Behind, BehindMean)));
					Spread = FMath::Max(Spread, static_cast<float>(FVector::Dist(A[i].Pos, Mean)));
					Turn = FMath::Max(Turn, FMath::RadiansToDegrees(static_cast<float>(A[i].Rot.AngularDistance(A[0].Rot))));
					ElbowLo = FMath::Min(ElbowLo, A[i].Elbow);
					ElbowHi = FMath::Max(ElbowHi, A[i].Elbow);
					if (i > 0)
					{
						Step = FMath::Max(Step, static_cast<float>(FVector::Dist(A[i].Pos, A[i - 1].Pos)));
					}
				}
				UE_LOG(LogShatteredOrbit, Log, TEXT("HOLDDRIFT %s  n=%3d  spread %5.2f cm  step %5.2f  turn %5.1f deg  (against the gun a frame before: %5.2f)  elbow %3.0f-%3.0f  at %s"),
					*Key, A.Num(), Spread, Step, Turn, Lag, ElbowLo, ElbowHi, *Mean.ToCompactString());
				if (Key.Contains(TEXT("fire")) && Key.EndsWith(TEXT("R")))
				{
					FString Series;
					for (int32 i = 0; i < FMath::Min(A.Num(), 48); ++i)
					{
						Series += FString::Printf(TEXT(" %.1f"), FVector::Dist(A[i].Pos, Mean));
					}
					UE_LOG(LogShatteredOrbit, Log, TEXT("HOLDSERIES %s:%s"), *Key, *Series);
				}
			}
		};
		auto FitReport = [Hero](const TCHAR* Label)
		{
			ASOCharacter* H = Hero();
			const ASOWeapon* W = H ? H->GetWeapon() : nullptr;
			if (!W)
			{
				return;
			}
			const bool bFirst = H->GetViewMode() == ESOViewMode::FirstPerson;
			const USOLocomotionAnimInstance::FHoldReport R = USOLocomotionAnimInstance::MeasureHold(bFirst ? W->GetRig() : W->GetRig(),
				bFirst ? H->GetMesh() : H->GetMesh());
			UE_LOG(LogShatteredOrbit, Log, TEXT("HOLDFIT %s %s: %s"), bFirst ? TEXT("FP") : TEXT("TP"), Label, *R.ToString());
		};
		const TSharedRef<FTransform> Start = MakeShared<FTransform>();
		Do(6.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			if (ASOCharacter* H = Hero())
			{
				FRandomStream Rng(FCrc::StrCrc32(*Arch));
				FSOWeaponInstance W = USOLootLibrary::MakeWeapon(FName(*Arch), 2, 20, Rng);
				W.Sight = TEXT("default");
				H->EquipInstance(W);
				*Start = H->GetActorTransform();
				if (ASOWeapon* Gun = H->GetWeapon())
				{
					UWorld* World = GetWorld();
					if (USOGunRigComponent* Rig = Gun->GetRig())
					{
						Rig->TransformUpdated.AddLambda([Drift, World, Rig, Gun](USceneComponent* C, EUpdateTransformFlags Flags, ETeleportType)
						{
							if (Drift->Phase == TEXT("fire") && World)
							{
								UE_LOG(LogShatteredOrbit, Log, TEXT("RIGMOVE %s frame %llu group %d flags %d at %s"), TEXT("gun"),
									GFrameCounter, static_cast<int32>(World->TickGroup), static_cast<int32>(Flags), *C->GetComponentLocation().ToCompactString());
							}
						});
					}
				}
			}
			View(ESOViewMode::FirstPerson);
		});
		struct FPhase { const TCHAR* Name; FVector2D Move; bool bSprint; bool bAim; bool bFire; float Yaw; };
		static const FPhase Phases[] = {
			{ TEXT("idle"), FVector2D(0, 0), false, false, false, 0.0f }, { TEXT("walk"), FVector2D(0, 1), false, false, false, 0.0f },
			{ TEXT("strafe"), FVector2D(1, 0), false, false, false, 0.0f }, { TEXT("turn"), FVector2D(0, 0), false, false, false, 120.0f },
			{ TEXT("sprint"), FVector2D(0, 1), true, false, false, 0.0f }, { TEXT("aim"), FVector2D(0, 0), false, true, false, 0.0f },
			{ TEXT("aimwalk"), FVector2D(0, 1), false, true, false, 0.0f }, { TEXT("aimturn"), FVector2D(0, 0), false, true, false, 60.0f },
			{ TEXT("fire"), FVector2D(0, 0), false, false, true, 0.0f } };
		for (const ESOViewMode Mode : { ESOViewMode::FirstPerson, ESOViewMode::ThirdPerson })
		{
			Act([=]() { View(Mode); });
			Do(1.5f, [=]() { FitReport(TEXT("at rest")); });
			for (const FPhase& P : Phases)
			{
				Act([=, this]()
				{
					if (ASOCharacter* H = Hero())
					{
						H->TeleportTo(Start->GetLocation(), Start->Rotator());
						H->GetCharacterMovement()->StopMovementImmediately();
						P.bSprint ? H->HandleSprintPressed() : H->HandleSprintReleased();
						if (ASOWeapon* W = H->GetWeapon())
						{
							W->SetAmmo(30, 300);
						}
					}
					CaptureMove = P.Move;
					Aim(P.bAim);
					Fire(P.bFire);
					Drift->Yaw = P.Yaw;
				});
				Do(0.6f, [=]() { Drift->Phase = P.Name; });                        // (settled: measured from here)
				Do(2.0f, [=, this]()
				{
					Drift->Phase.Reset();
					Drift->Yaw = 0.0f;
					CaptureMove = FVector2D::ZeroVector;
					Fire(false);
					Aim(false);
					if (ASOCharacter* H = Hero())
					{
						H->HandleSprintReleased();
					}
				});
				Do(0.4f, []() {});
			}
		}
		Do(0.2f, [=]()
		{
			Report();
			FWorldDelegates::OnWorldPostActorTick.Remove(Drift->Handle);
			FWorldDelegates::OnWorldPreActorTick.Remove(Drift->PreHandle);
		});
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 30)
	{
		// The HOLD (files k_<gun>_*): both hands on the gun from close, in both views. Third person: the body's hands on
		// the gun it carries, from the left, the right, below, above and the front. First person: what the player sees
		// at the hip and on the sights, then the first-person arms and gun from outside (they are shown to this camera
		// for the pictures: nobody else ever sees them). For judging whether the hands GRIP: palms on the gun, fingers
		// round it and not through it, wrists not bent back. -SOGuns=<archetype> (the rifle by default).
		FString Arch = TEXT("rifle");
		FParse::Value(FCommandLine::Get(), TEXT("SOGuns="), Arch, false);
		// a camera placed in a rig's own frame (+X barrel, +Y right, +Z up, cm): looking at Target from Dir
		auto RigCam = [this](const USOGunRigComponent* Rig, const FVector& Target, const FVector& Dir, float Distance, float Fov)
		{
			if (!Rig)
			{
				return;
			}
			if (!CaptureCamera)
			{
				CaptureCamera = GetWorld()->SpawnActor<ACameraActor>();
			}
			const FTransform T = Rig->GetComponentTransform();
			const FVector At = T.TransformPosition(Target);
			const FVector Eye = At + T.TransformVectorNoScale(Dir).GetSafeNormal() * Distance;
			const FVector Up = FMath::Abs(Dir.GetSafeNormal().Z) > 0.9f ? T.GetUnitAxis(EAxis::X) : T.GetUnitAxis(EAxis::Z);
			CaptureCamera->SetActorLocationAndRotation(Eye, FRotationMatrix::MakeFromXZ(At - Eye, Up).Rotator());
			if (ACameraActor* Cam = Cast<ACameraActor>(CaptureCamera))
			{
				Cam->GetCameraComponent()->SetFieldOfView(Fov);
				Cam->GetCameraComponent()->SetConstraintAspectRatio(false);
			}
			SetViewTarget(CaptureCamera);
		};
		Do(6.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			View(ESOViewMode::ThirdPerson);
			if (ASOCharacter* H = Hero())
			{
				SetControlRotation(FRotator(0.0f, H->GetActorRotation().Yaw + 90.0f, 0.0f));
				FRandomStream Rng(FCrc::StrCrc32(*Arch));
				FSOWeaponInstance W = USOLootLibrary::MakeWeapon(FName(*Arch), 2, 20, Rng);
				W.Sight = TEXT("default");
				H->EquipInstance(W);
			}
			if (ASOHUD* Hud = Cast<ASOHUD>(GetHUD()))
			{
				Hud->bShowHUD = false;
			}
		});
		const FString Tag = FString::Printf(TEXT("k_%s_"), *Arch);
		struct FView { const TCHAR* Name; FVector Dir; float Distance; };
		// (the grip is at the rig's origin; the fore hand about 30 cm ahead of it)
		const FView GripViews[] = {
			// (from below and ahead: the forearm comes to the grip from behind and the body stands to its left)
			{ TEXT("grip_right"), FVector(0.55f, 1, -0.45f), 27.0f }, { TEXT("grip_left"), FVector(0.5f, -1, -0.5f), 27.0f },
			{ TEXT("grip_behind"), FVector(-1, -0.6f, -0.5f), 28.0f }, { TEXT("grip_below"), FVector(0.1f, 0.3f, -1), 34.0f } };
		const FView ForeViews[] = {
			{ TEXT("fore_left"), FVector(0.15f, -1, 0.1f), 42.0f }, { TEXT("fore_right"), FVector(0.15f, 1, 0.1f), 42.0f },
			{ TEXT("fore_below"), FVector(0, -0.25f, -1), 40.0f }, { TEXT("fore_front"), FVector(1, -0.45f, 0.35f), 44.0f } };
		auto Fore = [Weapon](bool bFirst)
		{
			const ASOWeapon* W = Weapon();
			const USOGunRigComponent* Rig = W ? (bFirst ? W->GetRig() : W->GetRig()) : nullptr;
			return Rig ? Rig->GetLeftGrip().Wrist + FVector(0, 4.0f, 2.0f) : FVector(28.0f, 0, 2.0f);
		};
		// ---- third person
		Do(3.0f, [=, this]() {});
		for (const FView& V : GripViews)
		{
			Act([=, this]() { const ASOWeapon* W = Weapon(); RigCam(W ? W->GetRig() : nullptr, FVector(-1, 0, -5), V.Dir, V.Distance, 58.0f); });
			Snap(0.7f, Tag + TEXT("third_") + V.Name);
		}
		for (const FView& V : ForeViews)
		{
			Act([=, this]() { const ASOWeapon* W = Weapon(); RigCam(W ? W->GetRig() : nullptr, Fore(false), V.Dir, V.Distance, 40.0f); });
			Snap(0.7f, Tag + TEXT("third_") + V.Name);
		}
		// ---- first person as the player sees it
		Act([=, this]() { View(ESOViewMode::FirstPerson); if (ASOCharacter* H = Hero()) { SetViewTarget(H); } });
		Snap(2.0f, Tag + TEXT("first_1_hip"));
		Act([=, this]() { Look(-40.0f); });
		Snap(1.0f, Tag + TEXT("first_2_hip_down"));
		Act([=, this]() { Look(40.0f); });
		Snap(1.0f, Tag + TEXT("first_2b_hip_up"));
		Act([=, this]() { Look(0.0f); if (ASOCharacter* H = Hero()) { H->HandleAimPressed(); } });
		Snap(1.6f, Tag + TEXT("first_3_aim"));
		Act([=, this]() { if (ASOCharacter* H = Hero()) { H->HandleAimReleased(); } });
		// ---- the first-person arms and gun from outside
		Do(1.5f, [=, this]()
		{
			ASOCharacter* H = Hero();
			const ASOWeapon* W = Weapon();
			if (!H || !W)
			{
				return;
			}
			TArray<USceneComponent*> Shown, Some;                  // (GetChildrenComponents empties what it is given)
			if (USkeletalMeshComponent* Seen = H->GetMesh())
			{
				Shown.Add(Seen);
				Seen->GetChildrenComponents(true, Some);
				Shown.Append(Some);
			}
			if (USOGunRigComponent* Rig = W->GetRig())
			{
				Rig->GetChildrenComponents(true, Some);
				Shown.Append(Some);
			}
			for (USceneComponent* C : Shown)
			{
				if (UPrimitiveComponent* P = Cast<UPrimitiveComponent>(C))
				{
					P->SetOnlyOwnerSee(false);
					P->SetOwnerNoSee(false);
				}
			}
			H->GetMesh()->SetVisibility(false, true);             // (the body would stand in the picture)
			if (USOGunRigComponent* Third = W->GetRig())
			{
				Third->SetShown(false);
			}
		});
		for (const FView& V : GripViews)
		{
			Act([=, this]() { const ASOWeapon* W = Weapon(); RigCam(W ? W->GetRig() : nullptr, FVector(-1, 0, -5), V.Dir, V.Distance, 58.0f); });
			Snap(0.7f, Tag + TEXT("arms_") + V.Name);
		}
		for (const FView& V : ForeViews)
		{
			Act([=, this]() { const ASOWeapon* W = Weapon(); RigCam(W ? W->GetRig() : nullptr, Fore(true), V.Dir, V.Distance, 40.0f); });
			Snap(0.7f, Tag + TEXT("arms_") + V.Name);
		}
		Act([=, this]()
		{
			if (ASOCharacter* H = Hero())
			{
				H->GetMesh()->SetVisibility(true, true);
				if (const ASOWeapon* W = Weapon(); W && W->GetRig())
				{
					W->GetRig()->SetShown(true);
				}
				// what was fitted and how it holds: logged for the record
				const ASOWeapon* W = Weapon();
				if (USkeletalMeshComponent* Body = H->GetMesh())
				{
					const bool bArms = false;
					if (const USOLocomotionAnimInstance* Anim = Body ? Cast<USOLocomotionAnimInstance>(Body->GetAnimInstance()) : nullptr)
					{
						UE_LOG(LogShatteredOrbit, Display, TEXT("Hold: %s fitted %d, offsets R %s L %s"), bArms ? TEXT("arms") : TEXT("body"),
							Anim->HasFittedGrip() ? 1 : 0, *Anim->GetFittedOffset(false).ToCompactString(), *Anim->GetFittedOffset(true).ToCompactString());
						UE_LOG(LogShatteredOrbit, Display, TEXT("Hold: %s %s"), bArms ? TEXT("arms") : TEXT("body"),
							*USOLocomotionAnimInstance::MeasureHold(W ? (bArms ? W->GetRig() : W->GetRig()) : nullptr, Body).ToString());
					}
				}
			}
		});
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 29)
	{
		// Asset review (files r_<gun>_*): ONE gun by itself in the open (whoever holds it is hidden), from each flank,
		// from three quarters, and close: the receiver, the markings at a hand's breadth, the muzzle. What the
		// art-production specification asks to be judged in the game (docs/art/ASSET_PIPELINE.md, sections 10 and 14).
		// -SOGuns=<archetype> picks the gun (the reference rifle by default).
		FString Arch = TEXT("rifle");
		FParse::Value(FCommandLine::Get(), TEXT("SOGuns="), Arch, false);
		auto ReviewAt = [this, Weapon](const FVector& Local, const FVector& Side, float Distance, float Fov, bool bMuzzle)
		{
			const ASOWeapon* W = Weapon();
			if (!W)
			{
				return;
			}
			if (!CaptureCamera)
			{
				CaptureCamera = GetWorld()->SpawnActor<ACameraActor>();
			}
			FVector Origin, Extent;
			W->GetActorBounds(false, Origin, Extent);
			const FTransform T = W->GetActorTransform();
			FVector Target = Origin + T.TransformVectorNoScale(Local);
			// (the muzzle shot looks at the gun's OWN muzzle, a little back along the barrel: a fixed point ahead of
			// the middle was the rifle's muzzle and empty air in front of a handgun or an SMG)
			const USOGunRigComponent* Rig = W->GetRig();
			if (bMuzzle && Rig)
			{
				Target = Rig->GetMuzzleLocation() + T.TransformVectorNoScale(Local);
			}
			const FVector Eye = Target + T.TransformVectorNoScale(Side).GetSafeNormal() * Distance;
			CaptureCamera->SetActorLocationAndRotation(Eye, (Target - Eye).Rotation());
			if (ACameraActor* Cam = Cast<ACameraActor>(CaptureCamera))
			{
				Cam->GetCameraComponent()->SetFieldOfView(Fov);
				Cam->GetCameraComponent()->SetConstraintAspectRatio(false);
			}
			SetViewTarget(CaptureCamera);
			UE_LOG(LogShatteredOrbit, Display, TEXT("Asset review: bounds %s, extent %s"), *Origin.ToCompactString(), *Extent.ToCompactString());
		};
		Do(6.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			View(ESOViewMode::ThirdPerson);
			if (ASOCharacter* H = Hero())
			{
				FRandomStream Rng(FCrc::StrCrc32(*Arch));
				FSOWeaponInstance W = USOLootLibrary::MakeWeapon(FName(*Arch), 2, 20, Rng);
				W.Sight = TEXT("default");
				H->EquipInstance(W);
			}
			if (ASOHUD* Hud = Cast<ASOHUD>(GetHUD()))
			{
				Hud->bShowHUD = false;
			}
		});
		// (a gun seen for the first time has its textures BUILT now: pictures taken at once showed its own maps at a
		// low mip, its markings a smudge. Six seconds, then the pictures.)
		Do(6.0f, [=]() { if (ASOCharacter* H = Hero()) { H->SetActorHiddenInGame(true); } });
		const FString Tag = FString::Printf(TEXT("r_%s_"), *Arch);
		struct FView { const TCHAR* Name; FVector Local; FVector Side; float Distance; float Fov; bool bMuzzle = false; };
		const FView Views[] = {
			{ TEXT("1_left"), FVector(0, 0, 0), FVector(0, -1, 0.05f), 200.0f, 30.0f },
			{ TEXT("2_right"), FVector(0, 0, 0), FVector(0, 1, 0.05f), 200.0f, 30.0f },
			{ TEXT("3_quarter_left"), FVector(0, 0, 0), FVector(0.8f, -1, 0.35f), 190.0f, 30.0f },
			{ TEXT("4_quarter_right"), FVector(0, 0, 0), FVector(-0.8f, 1, 0.35f), 190.0f, 30.0f },
			{ TEXT("5_receiver_left"), FVector(-9, 0, 1), FVector(0, -1, 0.1f), 60.0f, 30.0f },
			{ TEXT("6_receiver_right"), FVector(-9, 0, 1), FVector(0, 1, 0.1f), 60.0f, 30.0f },
			{ TEXT("7_markings"), FVector(-6, 0, 0.5f), FVector(0, -1, 0.05f), 24.0f, 34.0f },
			{ TEXT("7b_serial"), FVector(4, 0, 0.5f), FVector(0, -1, 0.05f), 24.0f, 34.0f },
			{ TEXT("8_muzzle"), FVector(-6, 0, 0), FVector(0.5f, -1, 0.3f), 45.0f, 30.0f, true },
			{ TEXT("9_top"), FVector(-5, 0, 0), FVector(0, -0.15f, 1), 150.0f, 30.0f },
		};
		for (const FView& V : Views)
		{
			Act([=]() { ReviewAt(V.Local, V.Side, V.Distance, V.Fov, V.bMuzzle); });
			Snap(0.8f, Tag + V.Name);
		}
		Act([=]() { if (ASOCharacter* H = Hero()) { H->SetActorHiddenInGame(false); } });
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 28)
	{
		// Plasma (files p*): a light rifle firing, from the eye and from beside the line of fire (bolts in flight, their
		// wake, what they do to a wall), then a human rifle from the same place, then a light shotgun.
		auto Wield2 = [Hero](const TCHAR* Arch)
		{
			if (ASOCharacter* H = Hero())
			{
				FRandomStream Rng(FCrc::StrCrc32(Arch));
				FSOWeaponInstance Gun = USOLootLibrary::MakeWeapon(Arch, 2, 20, Rng);
				Gun.Sight = TEXT("default");
				H->EquipInstance(Gun);
			}
		};
		auto Beside2 = [this, Hero]()
		{
			ASOCharacter* H = Hero();
			if (!H)
			{
				return;
			}
			if (!CaptureCamera)
			{
				CaptureCamera = GetWorld()->SpawnActor<ACameraActor>();
			}
			const FVector F = FRotator(0.0f, GetControlRotation().Yaw, 0.0f).Vector();
			const FVector R = FVector::CrossProduct(FVector::UpVector, F);
			const FVector Mid = H->GetActorLocation() + F * 620.0f + FVector(0.0f, 0.0f, 40.0f);
			const FVector Eye = Mid + R * 760.0f - F * 120.0f + FVector(0.0f, 0.0f, 60.0f);
			CaptureCamera->SetActorLocationAndRotation(Eye, (Mid - Eye).Rotation());
			SetViewTarget(CaptureCamera);
		};
		auto Shoot = [Hero](bool bOn)
		{
			if (ASOCharacter* H = Hero())
			{
				if (ASOWeapon* Gun = H->GetWeapon())
				{
					bOn ? Gun->StartFire() : Gun->StopFire();
					UE_LOG(LogShatteredOrbit, Display, TEXT("Plasma check: %s %s (bolt speed %.0f m/s)"), Gun->GetData() ? *Gun->GetData()->Archetype.ToString() : TEXT("?"),
						bOn ? TEXT("firing") : TEXT("stopped"), Gun->GetData() ? Gun->GetData()->MuzzleVelocity : 0.0f);
				}
			}
		};
		Do(6.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			View(ESOViewMode::FirstPerson);
			Wield2(TEXT("auto"));
		});
		Do(1.2f, [=]() { Shoot(true); });
		Snap(0.30f, TEXT("p1_light_rifle_from_the_eye"));
		Do(0.3f, [=]() { Shoot(false); });
		Do(0.6f, [=, this]() { View(ESOViewMode::ThirdPerson); Beside2(); });
		Do(0.6f, [=]() { Shoot(true); });
		Snap(0.32f, TEXT("p2_light_rifle_from_beside"));
		Snap(0.21f, TEXT("p3_light_rifle_from_beside"));
		Do(0.2f, [=]() { Shoot(false); });
		Do(0.5f, [=]() { Wield2(TEXT("rifle")); });
		Do(1.0f, [=]() { Shoot(true); });
		Snap(0.32f, TEXT("p4_human_rifle_from_beside"));
		Do(0.2f, [=]() { Shoot(false); });
		Do(0.5f, [=]() { Wield2(TEXT("shotgun")); });
		Do(1.0f, [=]() { Shoot(true); });
		Snap(0.06f, TEXT("p5_light_shotgun_from_beside"));
		Do(0.2f, [=]() { Shoot(false); });
		// down the longest open lane from here, looked at from beside it: bolts in the air, each with its trail
		auto Lane = [this, Hero](float Along, float Off)
		{
			ASOCharacter* H = Hero();
			if (!H)
			{
				return;
			}
			const FVector Eye0 = H->GetActorLocation() + FVector(0.0f, 0.0f, 60.0f);
			float Best = -1.0f;
			float BestYaw = 0.0f;
			FCollisionQueryParams Query(TEXT("PlasmaLane"), false, H);
			for (int32 i = 0; i < 24; ++i)
			{
				const float Yaw = i * 15.0f;
				float Free = 1e9f;
				for (const float Fan : { -4.0f, 0.0f, 4.0f })                  // (a lane, not a slit)
				{
					FHitResult Hit;
					const FVector To = Eye0 + FRotator(0.0f, Yaw + Fan, 0.0f).Vector() * 12000.0f;
					Free = FMath::Min(Free, GetWorld()->LineTraceSingleByChannel(Hit, Eye0, To, ECC_Visibility, Query) ? Hit.Distance : 12000.0f);
				}
				if (Free > Best)
				{
					Best = Free;
					BestYaw = Yaw;
				}
			}
			SetControlRotation(FRotator(0.0f, BestYaw, 0.0f));
			UE_LOG(LogShatteredOrbit, Display, TEXT("Plasma check: the open lane is %.0f m long"), Best / 100.0f);
			if (!CaptureCamera)
			{
				CaptureCamera = GetWorld()->SpawnActor<ACameraActor>();
			}
			const FVector F = FRotator(0.0f, BestYaw, 0.0f).Vector();
			const FVector R = FVector::CrossProduct(FVector::UpVector, F);
			const FVector Mid = H->GetActorLocation() + F * Along + FVector(0.0f, 0.0f, 50.0f);
			FVector Eye = H->GetActorLocation() + R * Off + F * 120.0f + FVector(0.0f, 0.0f, 90.0f);
			FHitResult Wall;
			if (GetWorld()->LineTraceSingleByChannel(Wall, H->GetActorLocation() + FVector(0.0f, 0.0f, 60.0f), Eye, ECC_Visibility, Query)
				|| GetWorld()->LineTraceSingleByChannel(Wall, Eye, Mid, ECC_Visibility, Query))
			{
				Eye = H->GetActorLocation() - R * Off + F * 120.0f + FVector(0.0f, 0.0f, 90.0f);   // (the other side is the open one)
			}
			CaptureCamera->SetActorLocationAndRotation(Eye, (Mid - Eye).Rotation());
			SetViewTarget(CaptureCamera);
		};
		Do(0.5f, [=]() { Wield2(TEXT("auto")); });
		Do(0.8f, [=]() { Lane(900.0f, 380.0f); });
		Do(0.6f, [=]() { Shoot(true); });
		Snap(0.42f, TEXT("p6_light_rifle_down_the_lane"));
		Snap(0.17f, TEXT("p7_light_rifle_down_the_lane"));
		Do(0.2f, [=]() { Shoot(false); });
		Do(0.5f, [=]() { Wield2(TEXT("rifle")); });
		Do(0.9f, [=]() { Shoot(true); });
		Snap(0.42f, TEXT("p8_human_rifle_down_the_lane"));
		Do(0.2f, [=]() { Shoot(false); });
		Do(0.5f, [=]() { Wield2(TEXT("smg")); });
		Do(0.9f, [=]() { Shoot(true); });
		Snap(0.42f, TEXT("p9_light_smg_down_the_lane"));
		Do(0.2f, [=]() { Shoot(false); });
	}
	if (Set == 27)
	{
		// The Bearer (files g*): the gun carrier in front of the player, seen from three sides with its gun carried,
		// then with the gun on the player, then firing (it sets itself behind the gun).
		const TSharedRef<TWeakObjectPtr<ASOEnemy>> Body = MakeShared<TWeakObjectPtr<ASOEnemy>>();
		auto View3 = [this, Hero, Body](float Front, float Side, float Up)
		{
			ASOCharacter* H = Hero();
			ASOEnemy* E = Body->Get();
			if (!H || !E)
			{
				return;
			}
			if (!CaptureCamera)
			{
				CaptureCamera = GetWorld()->SpawnActor<ACameraActor>();
			}
			// (Front: toward the player from the creature; Side: to the creature's own right)
			const FVector ToPlayer = (H->GetActorLocation() - E->GetActorLocation()).GetSafeNormal2D();
			const FVector Right = FVector::CrossProduct(FVector::UpVector, -ToPlayer);
			const FVector Eye = E->GetActorLocation() + ToPlayer * Front + Right * Side + FVector(0.0f, 0.0f, Up);
			CaptureCamera->SetActorLocationAndRotation(Eye, (E->GetActorLocation() + FVector(0.0f, 0.0f, 5.0f) - Eye).Rotation());
			SetViewTarget(CaptureCamera);
		};
		Do(6.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			ASOCharacter* H = Hero();
			if (!H)
			{
				return;
			}
			const FVector Ahead = FRotator(0.0f, GetControlRotation().Yaw, 0.0f).Vector();
			FSOSpawnOptions Options;
			Options.bOnNav = false;
			ASOEnemy* E = USOSpeciesLibrary::Spawn(GetWorld(), TEXT("bearer"), H->GetActorLocation() + Ahead * 600.0f - FVector(0.0f, 0.0f, H->GetSimpleCollisionHalfHeight()),
				GetControlRotation().Yaw + 180.0f, Options);
			*Body = E;
			if (AController* Brain = E ? E->GetController() : nullptr)
			{
				Brain->UnPossess();
				Brain->Destroy();
			}
			if (E)
			{
				E->SetAlert(true);
			}
			UE_LOG(LogShatteredOrbit, Display, TEXT("Bearer check: %s, body %s, gun %s"), E ? TEXT("spawned") : TEXT("NOT spawned"),
				E && E->GetMesh()->GetSkeletalMeshAsset() ? TEXT("there") : TEXT("MISSING"), E && E->GetWeapon() ? TEXT("in hand") : TEXT("NONE"));
		});
		Do(1.5f, [=]() { View3(330.0f, 190.0f, 20.0f); });
		Snap(0.6f, TEXT("g1_front"));
		Do(0.5f, [=]() { View3(20.0f, 400.0f, 10.0f); });
		Snap(0.6f, TEXT("g2_side"));
		Do(0.5f, [=]() { View3(-330.0f, -200.0f, 40.0f); });
		Snap(0.6f, TEXT("g3_back"));
		Do(0.5f, [=, this]()
		{
			if (ASOEnemy* E = Body->Get())
			{
				E->SetAimTarget(Hero());
			}
			View3(300.0f, 240.0f, 10.0f);
		});
		Snap(1.6f, TEXT("g4_gun_on_the_player"));
		Do(0.3f, [=, this]()
		{
			if (ASOEnemy* E = Body->Get())
			{
				E->SetWantsFire(true);
			}
			View3(120.0f, 420.0f, 20.0f);
		});
		Do(0.5f, [=, this]() { if (ASOCharacter* H = Hero()) { H->Heal(500.0f); } });
		Snap(0.4f, TEXT("g5_firing"));
		Do(0.3f, [=, this]()
		{
			const ASOEnemy* E = Body->Get();
			const ASOCharacter* H = Hero();
			UE_LOG(LogShatteredOrbit, Display, TEXT("Bearer check: shots %d, firing %d, player %.0f + %.0f"), E ? E->GetShotsFired() : -1, E && E->IsFiring() ? 1 : 0,
				H ? H->GetHealth() : 0.0f, H ? H->GetShield() : 0.0f);
		});
	}
	if (Set == 26)
	{
		// What a hit does to a body (files h*): a stalker in front of the player, seen from beside it, hit in the head,
		// a shoulder, a leg and the trunk (each picture a moment after the blow), then hit hard enough to stumble.
		const TSharedRef<TWeakObjectPtr<ASOEnemy>> Body = MakeShared<TWeakObjectPtr<ASOEnemy>>();
		auto Blow = [this, Hero, Body](const TCHAR* Bone, float Share, bool bPrecise)
		{
			ASOCharacter* H = Hero();
			ASOEnemy* E = Body->Get();
			if (!H || !E)
			{
				return;
			}
			E->Heal(10000.0f);
			const FVector Dir = (E->GetActorLocation() - H->GetActorLocation()).GetSafeNormal();
			const FSOHitScope Where(Bone, E->GetActorLocation(), Dir, bPrecise);
			const float Done = USOCombatStatics::ApplyDamage(H, E, E->GetMaxHealth() * Share, bPrecise);
			UE_LOG(LogShatteredOrbit, Display, TEXT("Hit check: %s for %.0f: unsteady %.2f of %.2f, stumbles %d, checked %d, staggered %d"), Bone, Done, E->GetPoiseDamage(), E->Poise,
				E->GetStumbles(), E->IsChecked() ? 1 : 0, E->HasStatus(SOTags::Status_Stagger) ? 1 : 0);
		};
		Do(6.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			ASOCharacter* H = Hero();
			if (!H)
			{
				return;
			}
			const FVector Ahead = FRotator(0.0f, GetControlRotation().Yaw, 0.0f).Vector();
			const FVector Right = FVector::CrossProduct(FVector::UpVector, Ahead);
			FSOSpawnOptions Options;
			Options.bOnNav = false;
			ASOEnemy* E = USOSpeciesLibrary::Spawn(GetWorld(), TEXT("stalker_feral"), H->GetActorLocation() + Ahead * 520.0f - FVector(0.0f, 0.0f, H->GetSimpleCollisionHalfHeight()),
				GetControlRotation().Yaw + 180.0f, Options);
			*Body = E;
			if (AController* Brain = E ? E->GetController() : nullptr)
			{
				Brain->UnPossess(); // it stands: only the hits move it
				Brain->Destroy();
			}
			if (E)
			{
				E->SetAlert(true);
				E->GetCharacterMovement()->bRunPhysicsWithNoController = true; // (a stumble knocks it back: let it be moved)
				if (!CaptureCamera)
				{
					CaptureCamera = GetWorld()->SpawnActor<ACameraActor>();
				}
				// from beside it, a little in front: the player is to the picture's left
				const FVector Eye = E->GetActorLocation() + Right * 330.0f - Ahead * 60.0f + FVector(0.0f, 0.0f, 20.0f);
				CaptureCamera->SetActorLocationAndRotation(Eye, (E->GetActorLocation() + FVector(0.0f, 0.0f, 10.0f) - Eye).Rotation());
				SetViewTarget(CaptureCamera);
			}
			UE_LOG(LogShatteredOrbit, Display, TEXT("Hit check: stalker %s"), E ? TEXT("spawned") : TEXT("NOT spawned"));
		});
		Snap(1.0f, TEXT("h0_standing"));
		Do(1.4f, [=]() { Blow(TEXT("head"), 0.05f, false); }); // (well after the last picture: saving one stalls a frame)
		Snap(0.07f, TEXT("h1_head"));
		Do(1.4f, [=]() { Blow(TEXT("upperarm_L"), 0.05f, false); });
		Snap(0.07f, TEXT("h2_left_shoulder"));
		Do(1.4f, [=]() { Blow(TEXT("thigh_R"), 0.05f, false); });
		Snap(0.07f, TEXT("h3_right_leg"));
		Do(1.4f, [=]() { Blow(TEXT("chest"), 0.05f, false); });
		Snap(0.07f, TEXT("h4_trunk"));
		Do(2.5f, [=]() { Blow(TEXT("chest"), 0.3f, false); });
		Snap(0.12f, TEXT("h5_stumble_begins"));
		Snap(0.3f, TEXT("h6_reeling"));
		Do(1.5f, [=, this]()
		{
			const ASOEnemy* E = Body->Get();
			const ASOCharacter* H = Hero();
			UE_LOG(LogShatteredOrbit, Display, TEXT("Hit check: after the stumble it stands %.0f cm from the player (it began at 520), staggered %d"),
				E && H ? FVector::Dist2D(E->GetActorLocation(), H->GetActorLocation()) : -1.0f, E && E->HasStatus(SOTags::Status_Stagger) ? 1 : 0);
		});
	}
	if (Set == 25)
	{
		// The marksman and the gunner (files a*), with the AI debug view on: a marksman far off takes aim (its line
		// on the player), then a gunner keeps the place the player went to ground under fire.
		const TSharedRef<TWeakObjectPtr<ASOEnemy>> Marksman = MakeShared<TWeakObjectPtr<ASOEnemy>>();
		const TSharedRef<TWeakObjectPtr<ASOEnemy>> Gunner = MakeShared<TWeakObjectPtr<ASOEnemy>>();
		auto Put = [this, Hero](const TCHAR* Species, const FSOSpeciesVariant& Variant, float Ahead, bool bBrain) -> ASOEnemy*
		{
			ASOCharacter* H = Hero();
			if (!H)
			{
				return nullptr;
			}
			// open ground: the first heading (from where the player looks, widening to both sides) with nothing solid
			// on the way there at eye or at knee height; the player is turned to face it
			FVector F = FRotator(0.0f, GetControlRotation().Yaw, 0.0f).Vector();
			const FVector Eye = H->GetPawnViewLocation();
			const FVector Knee = H->GetActorLocation() - FVector(0.0f, 0.0f, 40.0f);
			const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
			for (int32 i = 0; i < 24; ++i)
			{
				const FVector Dir = FRotator(0.0f, GetControlRotation().Yaw + ((i % 2) ? -15.0f : 15.0f) * ((i + 1) / 2), 0.0f).Vector();
				if (!GetWorld()->LineTraceTestByObjectType(Eye, Eye + Dir * (Ahead + 200.0f), Solid) && !GetWorld()->LineTraceTestByObjectType(Knee, Knee + Dir * (Ahead + 200.0f), Solid))
				{
					F = Dir;
					break;
				}
			}
			SetControlRotation(F.Rotation());
			FSOSpawnOptions Options;
			Options.bOnNav = false;
			Options.bHunter = bBrain;
			Options.Variant = &Variant;
			ASOEnemy* E = USOSpeciesLibrary::Spawn(GetWorld(), Species, H->GetActorLocation() + F * Ahead - FVector(0.0f, 0.0f, H->GetSimpleCollisionHalfHeight()),
				F.Rotation().Yaw + 180.0f, Options);
			if (AController* Brain = E && !bBrain ? E->GetController() : nullptr)
			{
				Brain->UnPossess();
				Brain->Destroy();
			}
			return E;
		};
		Do(6.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			ConsoleCommand(TEXT("SOAIDebug"));
			View(ESOViewMode::FirstPerson);
			FSOSpeciesVariant V;
			V.Id = TEXT("veilborn_marksman");
			V.Species = TEXT("veilborn");
			V.Kit = TEXT("marksman");
			*Marksman = Put(TEXT("veilborn"), V, 1700.0f, false);
			UE_LOG(LogShatteredOrbit, Display, TEXT("AI check: marksman %s"), Marksman->IsValid() ? TEXT("spawned") : TEXT("NOT spawned"));
		});
		Do(1.0f, [=, this]()
		{
			if (ASOEnemy* E = Marksman->Get())
			{
				E->SetAbilityTarget(Hero());
				UE_LOG(LogShatteredOrbit, Display, TEXT("AI check: aim %s"), E->ActivateSlot(ESOAbilitySlot::Class) ? TEXT("begun") : TEXT("REFUSED"));
			}
		});
		Snap(0.7f, TEXT("a1_marksman_aiming"));
		Snap(0.55f, TEXT("a2_marksman_locked"));
		Do(0.6f, [=, this]()
		{
			const ASOCharacter* H = Hero();
			UE_LOG(LogShatteredOrbit, Display, TEXT("AI check: after the shot the player has %.0f + %.0f"), H ? H->GetHealth() : 0.0f, H ? H->GetShield() : 0.0f);
			if (ASOEnemy* E = Marksman->Get())
			{
				E->Destroy();
			}
			// a gunner with its brain, in front: it will fight, and the player then goes to ground
			FSOSpeciesVariant V;
			V.Id = TEXT("bulwark_gunner");
			V.Species = TEXT("bulwark");
			V.Weapon = TEXT("hmg");
			V.Range = 2.4f;
			V.Burst = 3.0f;
			V.BurstPause = 0.7f;
			V.bSuppressor = true;
			*Gunner = Put(TEXT("bulwark"), V, 1400.0f, true);
			if (ASOCharacter* Me = Hero())
			{
				Me->Heal(500.0f);
			}
		});
		Do(3.0f, [=, this]() { if (ASOCharacter* H = Hero()) { H->Heal(500.0f); } });
		Snap(0.1f, TEXT("a3_gunner_firing"));
		Do(0.1f, [=, this]()
		{
			const ASOCharacter* H = Hero();
			const ASOEnemy* E = Gunner->Get();
			UE_LOG(LogShatteredOrbit, Display, TEXT("AI check: gunner %s, shots %d, player under fire %d, player %.0f + %.0f"), E ? TEXT("there") : TEXT("gone"),
				E ? E->GetShotsFired() : -1, H && H->HasStatus(SOTags::Status_Suppressed) ? 1 : 0, H ? H->GetHealth() : 0.0f, H ? H->GetShield() : 0.0f);
		});
	}
	if (Set == 24)
	{
		// Her body in its base layer, the jacket and anything on the head off (files f*): from the side, the front,
		// the back and three quarters. A piece that hides more of the body than it covers shows here as a hole.
		Do(6.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			if (USOInventoryComponent* Inv = SOFindInventory(this))
			{
				Inv->SetBody(TEXT("female"));
				for (const FName Slot : { FName(TEXT("outer")), FName(TEXT("head")) })
				{
					if (const FSOArmorInstance* Worn = Inv->GetEquippedArmor(Slot))
					{
						const FString Uid = Worn->Uid;
						Inv->EquipArmor(Uid);
					}
				}
				UE_LOG(LogShatteredOrbit, Display, TEXT("Body check: body %s, top %s, outer %s"), *Inv->GetBody().ToString(),
					Inv->GetEquippedArmor(TEXT("top")) ? *Inv->GetEquippedArmor(TEXT("top"))->Item.ToString() : TEXT("none"),
					Inv->GetEquippedArmor(TEXT("outer")) ? *Inv->GetEquippedArmor(TEXT("outer"))->Item.ToString() : TEXT("none"));
			}
			View(ESOViewMode::ThirdPerson);
		});
		Do(2.0f, [=]() { Orbit(90.0f, 230.0f, 30.0f); });
		Snap(0.5f, TEXT("f1_her_side"));
		Act([=]() { Orbit(0.0f, 230.0f, 30.0f); });
		Snap(0.5f, TEXT("f2_her_front"));
		Act([=]() { Orbit(180.0f, 230.0f, 30.0f); });
		Snap(0.5f, TEXT("f3_her_back"));
		Act([=]() { Orbit(-50.0f, 230.0f, 30.0f); });
		Snap(0.5f, TEXT("f4_her_quarter"));
	}
	if (Set == 42)
	{
		// The Sarketh (files k*): every rank on its species, in a line in front of the player without their brains,
		// holding their guns (tools/blender/hero/sarketh_game.py): the line from the front and from three quarters,
		// then each one close from three quarters. The player is hidden.
		static const TCHAR* Ranks[] = { TEXT("stalker_feral"), TEXT("remnant"), TEXT("stalker"), TEXT("veilborn"), TEXT("bulwark"), TEXT("bearer"), TEXT("colossus") };
		static const TCHAR* Names[] = { TEXT("runner"), TEXT("levy"), TEXT("veteran"), TEXT("speaker"), TEXT("warden"), TEXT("bearer"), TEXT("commander") };
		const TSharedRef<TArray<TWeakObjectPtr<ASOEnemy>>> Line = MakeShared<TArray<TWeakObjectPtr<ASOEnemy>>>();
		const TSharedRef<FVector> Middle = MakeShared<FVector>(FVector::ZeroVector);
		const TSharedRef<FVector> Toward = MakeShared<FVector>(FVector::ForwardVector);
		auto Frame = [this, Middle, Toward](const FVector& At, float Back, float Side, float Up, float Fov = 50.0f)
		{
			if (!CaptureCamera)
			{
				CaptureCamera = GetWorld()->SpawnActor<ACameraActor>();
			}
			const FVector Right = FVector::CrossProduct(FVector::UpVector, *Toward);
			const FVector Eye = At - *Toward * Back + Right * Side + FVector(0.0f, 0.0f, Up);
			CaptureCamera->SetActorLocationAndRotation(Eye, (At - Eye).Rotation());
			if (UCameraComponent* Cam = CaptureCamera->FindComponentByClass<UCameraComponent>())
			{
				Cam->SetFieldOfView(Fov);
			}
			SetViewTarget(CaptureCamera);
		};
		Do(5.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			ASOCharacter* H = Hero();
			if (!H)
			{
				return;
			}
			// open floor for the line: rings round the player, each spot a box clear of anything (the line, 11 m by 3 m
			// and 2.6 m tall) with floor under it, and the camera's place 7 m off on the player's side clear and in sight
			const FVector Feet = H->GetActorLocation() - FVector(0.0f, 0.0f, H->GetSimpleCollisionHalfHeight());
			FCollisionQueryParams Q(SCENE_QUERY_STAT(SarkethLine), false, H);
			TArray<AActor*> Carried;
			H->GetAttachedActors(Carried, true, true);
			Q.AddIgnoredActors(Carried);
			bool bFound = false;
			for (float Ring = 900.0f; Ring <= 3300.0f && !bFound; Ring += 600.0f)
			{
				for (int32 k = 0; k < 16 && !bFound; ++k)
				{
					const FVector Out = FRotator(0.0f, GetControlRotation().Yaw + k * 22.5f, 0.0f).Vector();
					const FVector At = Feet + Out * Ring;
					FHitResult Floor;
					if (!GetWorld()->LineTraceSingleByChannel(Floor, At + FVector(0, 0, 300), At - FVector(0, 0, 400), ECC_Visibility, Q))
					{
						continue;
					}
					const FVector Toward_ = -Out;                                       // (the line faces the player)
					const FVector Side_ = FVector::CrossProduct(FVector::UpVector, Toward_);
					const FVector Mid = Floor.ImpactPoint;
					const FQuat Facing = Toward_.ToOrientationQuat();
					const bool bLineClear = !GetWorld()->OverlapAnyTestByChannel(Mid + FVector(0, 0, 145), Facing, ECC_Visibility,
						FCollisionShape::MakeBox(FVector(170.0f, 560.0f, 125.0f)), Q);
					const FVector Cam = Mid - Toward_ * 700.0f + FVector(0, 0, 170);
					FHitResult Block;
					const bool bCamClear = !GetWorld()->OverlapAnyTestByChannel(Cam, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(60.0f), Q)
						&& !GetWorld()->LineTraceSingleByChannel(Block, Cam, Mid + FVector(0, 0, 120), ECC_Visibility, Q)
						&& !GetWorld()->LineTraceSingleByChannel(Block, Cam, Mid + Side_ * 500.0f + FVector(0, 0, 120), ECC_Visibility, Q)
						&& !GetWorld()->LineTraceSingleByChannel(Block, Cam, Mid - Side_ * 500.0f + FVector(0, 0, 120), ECC_Visibility, Q);
					if (bLineClear && bCamClear)
					{
						*Middle = Mid;
						*Toward = Toward_;
						bFound = true;
					}
				}
			}
			if (!bFound)
			{
				*Toward = FRotator(0.0f, GetControlRotation().Yaw, 0.0f).Vector();
				*Middle = Feet + *Toward * 620.0f;
			}
			UE_LOG(LogShatteredOrbit, Display, TEXT("Sarketh lineup: %s"), bFound ? TEXT("open floor found") : TEXT("no open floor: in front of the player"));
			const FVector Right = FVector::CrossProduct(FVector::UpVector, *Toward);
			for (int32 i = 0; i < static_cast<int32>(UE_ARRAY_COUNT(Ranks)); ++i)
			{
				const FVector At = *Middle + Right * (static_cast<float>(i) - 3.0f) * 160.0f;
				ASOEnemy* E = USOSpeciesLibrary::Spawn(GetWorld(), Ranks[i], At, (-*Toward).Rotation().Yaw);
				if (AController* Brain = E ? E->GetController() : nullptr)
				{
					Brain->UnPossess();                                      // (they stand for the pictures)
					Brain->Destroy();
				}
				if (E)
				{
					E->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
				}
				Line->Add(E);
				UE_LOG(LogShatteredOrbit, Display, TEXT("Sarketh lineup: %s (%s) %s, body %s, %.0f cm tall"), Names[i], Ranks[i], E ? TEXT("in place") : TEXT("NOT SPAWNED"),
					E && E->GetMesh()->GetSkeletalMeshAsset() ? *E->GetMesh()->GetSkeletalMeshAsset()->GetName() : TEXT("NONE"),
					E ? E->GetMesh()->Bounds.BoxExtent.Z * 2.0f : 0.0f);
			}
			H->SetActorHiddenInGame(true);
			for (AActor* A : Carried)
			{
				A->SetActorHiddenInGame(true);                              // (its guns too)
			}
		});
		Do(2.0f, [=]() { Frame(*Middle + FVector(0.0f, 0.0f, 110.0f), 700.0f, 0.0f, 60.0f, 74.0f); });
		Snap(0.4f, TEXT("k1_line_front"));
		Act([=]() { Frame(*Middle + FVector(0.0f, 0.0f, 110.0f), 620.0f, -330.0f, 90.0f, 70.0f); });
		Snap(0.4f, TEXT("k2_line_quarter"));
		for (int32 i = 0; i < static_cast<int32>(UE_ARRAY_COUNT(Ranks)); ++i)
		{
			Act([=]()
			{
				if (ASOEnemy* E = (*Line).IsValidIndex(i) ? (*Line)[i].Get() : nullptr)
				{
					const float Tall = FMath::Max(150.0f, E->GetMesh()->Bounds.BoxExtent.Z * 2.0f);
					Frame(E->GetActorLocation() + FVector(0.0f, 0.0f, Tall * 0.08f), Tall * 1.5f, -Tall * 0.35f, Tall * 0.10f);
				}
			});
			Snap(0.4f, FString::Printf(TEXT("k3_%d_%s"), i + 1, Names[i]));
		}
	}
	if (Set == 23)
	{
		// A boss's attacks (files b*): the Colossus put in front of the player without its brain and each of its moves
		// used by hand: the warning on the ground part way through the wind-up, then the blow; the marks that burst;
		// the volley; the shield with the boss bar. Logs what each did.
		const TSharedRef<TWeakObjectPtr<ASOColossus>> Giant = MakeShared<TWeakObjectPtr<ASOColossus>>();
		auto Watch = [this, Hero, Giant](float Back, float Up, float Side)
		{
			ASOCharacter* H = Hero();
			ASOColossus* C = Giant->Get();
			if (!H || !C)
			{
				return;
			}
			if (!CaptureCamera)
			{
				CaptureCamera = GetWorld()->SpawnActor<ACameraActor>();
			}
			const FVector To = (C->GetActorLocation() - H->GetActorLocation()).GetSafeNormal2D();
			const FVector Right = FVector::CrossProduct(FVector::UpVector, To);
			const FVector Eye = H->GetActorLocation() - To * Back + Right * Side + FVector(0.0f, 0.0f, Up);
			const FVector At = (H->GetActorLocation() + C->GetActorLocation()) * 0.5f - FVector(0.0f, 0.0f, 40.0f);
			CaptureCamera->SetActorLocationAndRotation(Eye, (At - Eye).Rotation());
			SetViewTarget(CaptureCamera);
		};
		auto Use = [this, Hero, Giant](ESOAbilitySlot Slot, const TCHAR* What)
		{
			ASOCharacter* H = Hero();
			ASOColossus* C = Giant->Get();
			if (!H || !C)
			{
				return;
			}
			H->Heal(500.0f);
			C->SetAbilityTarget(H);
			const bool bUsed = C->ActivateSlot(Slot);
			const USOFxSubsystem* Fx = GetWorld()->GetSubsystem<USOFxSubsystem>();
			UE_LOG(LogShatteredOrbit, Display, TEXT("Boss check: %s %s; player %.0f + %.0f; warnings on the ground %d"), What, bUsed ? TEXT("begun") : TEXT("REFUSED"),
				H->GetHealth(), H->GetShield(), Fx ? Fx->GetNumWarnings() : -1);
		};
		auto Report = [this, Hero, Giant](const TCHAR* When)
		{
			const ASOCharacter* H = Hero();
			const ASOColossus* C = Giant->Get();
			const USOFxSubsystem* Fx = GetWorld()->GetSubsystem<USOFxSubsystem>();
			if (H && C)
			{
				UE_LOG(LogShatteredOrbit, Display, TEXT("Boss check: %s: player %.0f + %.0f; boss %.0f of %.0f, phase %d, kit %s, immune %d, reeling %d; warnings %d"), When,
					H->GetHealth(), H->GetShield(), C->GetHealth(), C->GetMaxHealth(), C->GetBoss() ? C->GetBoss()->GetPhase() : -1,
					C->GetAbilitySet() ? *C->GetAbilitySet()->KitId.ToString() : TEXT("NONE"), C->IsImmune() ? 1 : 0, C->IsStaggered() ? 1 : 0, Fx ? Fx->GetNumWarnings() : -1);
			}
		};
		Do(6.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			ASOCharacter* H = Hero();
			if (!H)
			{
				return;
			}
			const FVector Ahead = FRotator(0.0f, GetControlRotation().Yaw, 0.0f).Vector();
			const float Half = GetDefault<ASOColossus>()->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			const FVector Feet = H->GetActorLocation() - FVector(0.0f, 0.0f, H->GetSimpleCollisionHalfHeight());
			FActorSpawnParameters P;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			ASOColossus* C = GetWorld()->SpawnActor<ASOColossus>(Feet + Ahead * 430.0f + FVector(0.0f, 0.0f, Half + 4.0f), FRotator(0.0f, GetControlRotation().Yaw + 180.0f, 0.0f), P);
			*Giant = C;
			if (AController* Brain = C ? C->GetController() : nullptr)
			{
				Brain->UnPossess(); // each move is used by hand here
				Brain->Destroy();
			}
			if (C)
			{
				C->SetAlert(true);
				USOCombatStatics::ApplyDamage(H, C, 60.0f, false); // (hurt: its bar comes up)
			}
			if (USOFxSubsystem* Fx = GetWorld()->GetSubsystem<USOFxSubsystem>())
			{
				// (the warning's material compiles the first time it is drawn in an editor's game: drawn once here, out
				// of the pictures, so the first real one is not the engine's stand-in)
				Fx->Warn(Feet - Ahead * 3000.0f, 40.0f, 180.0f, 0.0f, 0.5f, FLinearColor::Black);
			}
			UE_LOG(LogShatteredOrbit, Display, TEXT("Boss check: colossus %s, boss table %s (%d phases), kit %s"), C ? TEXT("spawned") : TEXT("NOT spawned"),
				C && C->GetBoss() ? TEXT("yes") : TEXT("NONE"), C && C->GetBoss() ? C->GetBoss()->NumPhases() : 0,
				C && C->GetAbilitySet() ? *C->GetAbilitySet()->KitId.ToString() : TEXT("NONE"));
		});
		Do(4.0f, [=]() { Watch(560.0f, 420.0f, -330.0f); });
		Snap(0.3f, TEXT("b0_colossus"));
		Act([=]() { Use(ESOAbilitySlot::Class, TEXT("slam")); });
		Snap(0.75f, TEXT("b1_slam_warning"));
		Snap(0.5f, TEXT("b2_slam_landed"));
		Do(1.6f, [=]() { Report(TEXT("after the slam")); Use(ESOAbilitySlot::Melee, TEXT("sweep")); });
		Snap(0.6f, TEXT("b3_sweep_warning"));
		Snap(0.4f, TEXT("b4_sweep_landed"));
		Do(2.0f, [=, this]()
		{
			Report(TEXT("after the sweep"));
			ASOCharacter* H = Hero();
			ASOColossus* C = Giant->Get();
			if (H && C)
			{
				// back where it stood (the sweep threw it), further off, and the second phase's kit
				const FVector Away = (H->GetActorLocation() - C->GetActorLocation()).GetSafeNormal2D();
				H->SetActorLocation(C->GetActorLocation() + C->GetActorForwardVector() * 1100.0f + FVector(0.0f, 0.0f, 20.0f));
				H->GetCharacterMovement()->Velocity = FVector::ZeroVector;
				C->GrantAbilitySet(USOAbilitySet::Load(TEXT("colossus_choir")));
			}
		});
		Do(0.6f, [=]() { Watch(700.0f, 520.0f, 420.0f); Use(ESOAbilitySlot::Ultimate, TEXT("the ground breaking open")); });
		Snap(1.8f, TEXT("b5_marks_filling"));
		Snap(0.75f, TEXT("b6_marks_burst"));
		Do(1.5f, [=]() { Report(TEXT("after the marks")); Use(ESOAbilitySlot::Grenade, TEXT("barrage")); });
		Snap(1.3f, TEXT("b7_barrage"));
		Do(2.5f, [=, this]()
		{
			Report(TEXT("after the barrage"));
			ASOCharacter* H = Hero();
			ASOColossus* C = Giant->Get();
			if (H && C)
			{
				H->Heal(500.0f);
				USOCombatStatics::ApplyDamage(H, C, C->GetMaxHealth() * 0.4f, false); // past two thirds: the shield
			}
		});
		Snap(1.2f, TEXT("b8_shielded"));
		Do(0.3f, [=, this]()
		{
			Report(TEXT("shield up"));
			if (ASOColossus* C = Giant->Get())
			{
				const TArray<TWeakObjectPtr<ASOConduit>> Conduits = C->GetConduits();
				for (const TWeakObjectPtr<ASOConduit>& K : Conduits)
				{
					if (K.IsValid())
					{
						USOCombatStatics::ApplyDamage(Hero(), K.Get(), 50000.0f, false);
					}
				}
			}
		});
		Snap(0.8f, TEXT("b9_reeling"));
		Do(0.2f, [=]() { Report(TEXT("conduits down")); });
	}
	if (Set == 18)
	{
		// The gun in first person (files v_<gun>_<sight>_<view>): at the hip, on the sights, and firing on the sights,
		// with every sight the gun may carry. For checking the sight pictures, the flash, the tracer and how much of the
		// gun shows.
		static const TCHAR* Guns[] = { TEXT("rifle"), TEXT("auto"), TEXT("hmg"), TEXT("scout"), TEXT("shotgun"), TEXT("sidearm"),
			TEXT("energy"), TEXT("spitter"), TEXT("smg"), TEXT("pump"), TEXT("dmr"), TEXT("handcannon"), TEXT("pistol"), TEXT("carbine") };
		Do(6.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			if (ASOCharacter* H = Hero())
			{
				SetControlRotation(FRotator(0.0f, H->GetActorRotation().Yaw + 90.0f, 0.0f));   // the open side of the range
				View(ESOViewMode::FirstPerson);
				SetViewTarget(H);
			}
		});
		// the flash by itself, in front of the eye: a round's, a bolt of light's, a living gun's; from the side (top row)
		// and three quarters on (bottom row), time nearly stopped
		Do(1.0f, [=, this]()
		{
			USOFxSubsystem* Fx = GetWorld()->GetSubsystem<USOFxSubsystem>();
			FVector Eye;
			FRotator Look;
			GetPlayerViewPoint(Eye, Look);
			const FVector F = Look.Vector(), R = FRotationMatrix(Look).GetUnitAxis(EAxis::Y), U = FRotationMatrix(Look).GetUnitAxis(EAxis::Z);
			const FLinearColor Colors[] = { FLinearColor(1.0f, 0.74f, 0.4f), FLinearColor(0.44f, 0.91f, 1.0f), FLinearColor(0.61f, 1.0f, 0.29f) };
			for (int32 i = 0; Fx && i < 3; ++i)
			{
				Fx->MuzzleFlash(Eye + F * 160.0f + R * (i - 1) * 62.0f - R * 14.0f + U * 22.0f, R, 1.0f, false, Colors[i]);
				Fx->MuzzleFlash(Eye + F * 160.0f + R * (i - 1) * 62.0f - U * 24.0f, (R * 0.5f - F * 0.86f).GetSafeNormal(), 1.0f, false, Colors[i]);
			}
			UGameplayStatics::SetGlobalTimeDilation(this, 0.02f);
		});
		Snap(0.0f, TEXT("v_0_flashes"));
		Act([=, this]() { UGameplayStatics::SetGlobalTimeDilation(this, 1.0f); });
		// (a shot's still is taken the moment the round leaves, with time nearly stopped from there: the flash lives
		// three frames)
		TSharedRef<int32> Shots = MakeShared<int32>(0);
		TFunction<bool()> Fired = [=, this]()
		{
			const ASOCharacter* H = Hero();
			if (H && H->GetWeapon() && H->GetWeapon()->GetShotsFired() != *Shots)
			{
				UGameplayStatics::SetGlobalTimeDilation(this, 0.02f);
				return true;
			}
			return false;
		};
		const USOLootTables* Tables = USOLootLibrary::GetTables();
		// -SOGuns=<archetype>[,...] picks the guns (every gun of the list above by default)
		TArray<FString> Picked;
		FString List;
		if (FParse::Value(FCommandLine::Get(), TEXT("SOGuns="), List, false))
		{
			List.ParseIntoArray(Picked, TEXT(","), true);
		}
		else
		{
			for (const TCHAR* G : Guns)
			{
				Picked.Add(G);
			}
		}
		for (const FString& A : Picked)
		{
			const FSOArchetypeEntry* Entry = Tables ? Tables->Archetypes.FindByPredicate([&](const FSOArchetypeEntry& E) { return E.Id == FName(*A); }) : nullptr;
			const USOWeaponData* Data = Entry ? Entry->Data.LoadSynchronous() : nullptr;
			if (!Data)
			{
				continue;
			}
			bool bFirst = true;
			for (const FName SightId : Data->Sights)
			{
				const FString S = SightId.ToString();
				Do(0.3f, [=]()
				{
					if (ASOCharacter* H = Hero())
					{
						FRandomStream Rng(FCrc::StrCrc32(*A));
						FSOWeaponInstance Copy = USOLootLibrary::MakeWeapon(*A, 2, 20, Rng);
						Copy.Sight = SightId;
						H->EquipInstance(Copy);
					}
				});
				if (bFirst)
				{
					Snap(0.9f, FString::Printf(TEXT("v_%s_%s_1_hip"), *A, *S));
					// (time nearly stopped as the round leaves: the flash lives three frames)
					Act([=]() { if (ASOCharacter* H = Hero(); H && H->GetWeapon()) { *Shots = H->GetWeapon()->GetShotsFired(); H->GetWeapon()->StartFire(); } });
					Snap(0.0f, FString::Printf(TEXT("v_%s_%s_2_hipfire"), *A, *S), Fired);
					Act([=, this]() { UGameplayStatics::SetGlobalTimeDilation(this, 1.0f); if (ASOCharacter* H = Hero(); H && H->GetWeapon()) { H->GetWeapon()->StopFire(); } });
				}
				Do(bFirst ? 0.5f : 0.9f, [=]() { if (ASOCharacter* H = Hero()) { H->HandleAimPressed(); } });
				Snap(0.9f, FString::Printf(TEXT("v_%s_%s_3_aim"), *A, *S));
				Act([=]() { if (ASOCharacter* H = Hero(); H && H->GetWeapon()) { *Shots = H->GetWeapon()->GetShotsFired(); H->GetWeapon()->StartFire(); } });
				Snap(0.0f, FString::Printf(TEXT("v_%s_%s_4_aimfire"), *A, *S), Fired);
				Act([=, this]() { UGameplayStatics::SetGlobalTimeDilation(this, 1.0f); if (ASOCharacter* H = Hero()) { if (H->GetWeapon()) { H->GetWeapon()->StopFire(); } H->HandleAimReleased(); } });
				bFirst = false;
			}
		}
	}
	if (CaptureCues.Num() > 0)
	{
		// one of the sets above: it is the whole run (they used to carry on into the default series)
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 17)
	{
		// Meridian (L_Meridian): the torch in a dark shop of the mall, first person then third (files t*). The
		// operation is held so nothing walks in.
		for (TActorIterator<ASOOperation> It(GetWorld()); It; ++It)
		{
			It->SetActorTickEnabled(false);
		}
		Act([this, Hero, View]()
		{
			if (ASOCharacter* H = Hero())
			{
				H->SetActorLocation(FVector(-146200.0f, 2500.0f, 100.0f));      // plan E 25, N -1462: just inside a shop
				SetControlRotation(FRotator(-4.0f, 80.0f, 0.0f));
				H->SetFlashlight(true);
				View(ESOViewMode::FirstPerson);
				SetViewTarget(H);
			}
		});
		Snap(5.0f, TEXT("t1_torch_first"));
		Act([this]() { SetControlRotation(FRotator(-10.0f, 125.0f, 0.0f)); });
		Snap(1.5f, TEXT("t2_torch_first_side"));
		Act([this, View]() { View(ESOViewMode::ThirdPerson); SetControlRotation(FRotator(-6.0f, 80.0f, 0.0f)); });
		Snap(2.0f, TEXT("t3_torch_third"));
	}
	if (Set == 16)
	{
		// Meridian (L_Meridian): the operation's opening as a player sees it (files o*): why anyone goes, a line at a
		// time, then what comes over the radio at the first stage.
		for (int32 i = 1; i <= 8; ++i)
		{
			Snap(i == 1 ? 6.0f : 5.5f, FString::Printf(TEXT("o%d_opening"), i));
		}
	}
	if (Set == 9)
	{
		// Meridian (L_Meridian): a camera tour of the route, then each of the Altered posed in the plaza and the
		// Colossus on the Crown (files m*). The operation is held so no wave walks into the pictures.
		for (TActorIterator<ASOOperation> It(GetWorld()); It; ++It)
		{
			It->SetActorTickEnabled(false);
		}
		auto Cam = [this](const FVector& PlanEye, const FVector& PlanAt)
		{
			// plan metres (E, N, up) -> world cm (X = N, Y = E)
			const FVector Eye(PlanEye.Y * 100.0f, PlanEye.X * 100.0f, PlanEye.Z * 100.0f);
			const FVector At(PlanAt.Y * 100.0f, PlanAt.X * 100.0f, PlanAt.Z * 100.0f);
			if (!CaptureCamera)
			{
				CaptureCamera = GetWorld()->SpawnActor<ACameraActor>();
			}
			if (ACameraActor* CamActor = Cast<ACameraActor>(CaptureCamera)) { CamActor->GetCameraComponent()->SetFieldOfView(75.0f); }
			CaptureCamera->SetActorLocationAndRotation(Eye, (At - Eye).Rotation());
			SetViewTarget(CaptureCamera);
		};
		auto Pose = [this](UClass* Class, const FVector& Plan, float Yaw)
		{
			FActorSpawnParameters P;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
			const ASOEnemy* Cdo = Cast<ASOEnemy>(Class->GetDefaultObject());
			const float Half = Cdo ? Cdo->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.0f;
			if (ASOEnemy* E = GetWorld()->SpawnActor<ASOEnemy>(Class, FVector(Plan.Y * 100.0f, Plan.X * 100.0f, Plan.Z * 100.0f + Half + 5.0f), FRotator(0, Yaw, 0), P))
			{
				if (AController* AI = E->GetController())
				{
					AI->SetActorTickEnabled(false);
				}
			}
		};
		struct FView { const TCHAR* Name; FVector Eye, At; };
		const FView Views[] = {
			// the long way in (files s*): the city's edge, the estate, the mall, the station, the canal
			{ TEXT("s01_pad"), FVector(3, -2304, 1.7), FVector(0, -2200, 5) },
			{ TEXT("s02_toll"), FVector(4, -2152, 1.7), FVector(0, -2110, 3) },
			{ TEXT("s03_gatehouse"), FVector(0, -1980, 1.7), FVector(0, -1940, 5) },
			{ TEXT("s04_lobby"), FVector(0, -1957, 1.7), FVector(2, -1925, 1.6) },
			{ TEXT("s05_yard"), FVector(0, -1916, 1.7), FVector(0, -1840, 3) },
			{ TEXT("s06_alley"), FVector(0, -1786, 1.7), FVector(0, -1700, 4) },
			{ TEXT("s07_forecourt"), FVector(0, -1636, 1.7), FVector(0, -1598, 4) },
			{ TEXT("s08_mall"), FVector(0, -1594, 1.7), FVector(0, -1500, 3) },
			{ TEXT("s09_gallery"), FVector(-15, -1566, 6.7), FVector(4, -1470, 4) },
			{ TEXT("s10_rotunda"), FVector(-13, -1478, 1.7), FVector(2, -1448, 2) },
			{ TEXT("s11_gate"), FVector(0, -1362, 1.7), FVector(0, -1300, 2) },
			{ TEXT("s12_stair"), FVector(0, -1290, 1.7), FVector(0, -1245, -2) },
			{ TEXT("s13_hall"), FVector(0, -1233, -4.3), FVector(0, -1200, -4.6) },
			{ TEXT("s14_platform"), FVector(1, -1196, -4.3), FVector(0, -1120, -4.8) },
			{ TEXT("s15_tunnel"), FVector(0, -1086, -5.5), FVector(0, -1030, -5.5) },
			{ TEXT("s16_canal"), FVector(0, -877, -3.3), FVector(0, -800, -2) },
			{ TEXT("s17_pump"), FVector(3, -745, -3.3), FVector(0, -700, -1) },
			{ TEXT("s18_causeway"), FVector(45, -552, 1.7), FVector(30, -500, 2) },
			{ TEXT("s19_aerial_south"), FVector(150, -2250, 150), FVector(0, -1900, 0) },
			// each district's landmark, and the growth where it is thickest (files l*)
			{ TEXT("l1_tower"), FVector(6, -2300, 1.7), FVector(-47, -2292, 20) },
			{ TEXT("l2_gantry"), FVector(0, -2034, 1.7), FVector(0, -1988, 10) },
			{ TEXT("l3_slabs"), FVector(20, -1900, 1.7), FVector(-84, -1852, 45) },
			{ TEXT("l4_arch"), FVector(0, -1640, 1.7), FVector(0, -1604, 11) },
			{ TEXT("l5_canopy"), FVector(-12, -1292, 1.7), FVector(2, -1256, 5) },
			{ TEXT("l6_annex"), FVector(11, -788, -3.3), FVector(-48, -736, 9) },
			{ TEXT("l7_cooling"), FVector(-9, -792, -3.3), FVector(77, -764, 20) },
			{ TEXT("l8_gunship"), FVector(23, -478, 1.7), FVector(22, -503, 2.0) },
			{ TEXT("l9_dome"), FVector(26, -22, 1.7), FVector(-98, 16, 46) },
			{ TEXT("l10_grove"), FVector(9, -646, -3.3), FVector(-4, -668, 0) },
			{ TEXT("l11_moss"), FVector(40, -522, 1.7), FVector(31, -513, 0.3) },
			// the mall's shops (files i*), the things that stop the player and the buildings that can be walked into (files b*)
			{ TEXT("i1_concourse"), FVector(-4, -1594, 1.7), FVector(10, -1540, 2.4) },
			{ TEXT("i2_shop"), FVector(17, -1570, 1.7), FVector(30, -1570, 1.4) },
			{ TEXT("i3_books"), FVector(-17, -1474, 1.7), FVector(-30, -1474, 1.4) },
			{ TEXT("i4_cafe"), FVector(17, -1426, 1.7), FVector(30, -1426, 1.4) },
			{ TEXT("i5_inside"), FVector(24.5, -1543, 1.7), FVector(33, -1549, 1.2) },
			{ TEXT("i6_gallery"), FVector(-14, -1590, 6.7), FVector(-16, -1540, 7.2) },
			{ TEXT("b1_boxes"), FVector(7, -2298, 2.2), FVector(14, -2322, 5) },
			{ TEXT("b2_row"), FVector(-6, -2260, 1.7), FVector(44, -2236, 5) },
			{ TEXT("b3_door"), FVector(-28, -2290, 1.7), FVector(-39, -2292.2, 1.5) },
			{ TEXT("b4_inside"), FVector(-41.5, -2292.2, 1.7), FVector(-52, -2286, 1.3) },
			{ TEXT("b5_quarantine"), FVector(0, -1990, 1.7), FVector(-40, -1973, 5) },
			{ TEXT("b6_yard_block"), FVector(10, -1880, 1.7), FVector(-46, -1868, 5) },
			{ TEXT("b7_alley_room"), FVector(0, -1760, 1.7), FVector(9.5, -1750, 1.6) },
			{ TEXT("b8_forecourt"), FVector(0, -1625, 1.7), FVector(37, -1630, 5) },
			// the ground under the terraces and round the Crown, where a fall lands (files e*)
			{ TEXT("e1_yard"), FVector(74, 30, 1.7), FVector(88, 64, 9) },
			{ TEXT("e2_under_bridge"), FVector(4, 122, 1.7), FVector(0, 190, 9) },
			{ TEXT("e3_plate"), FVector(-22, 150, 1.7), FVector(-40, 172, 6) },
			{ TEXT("e4_ribs"), FVector(20, 236, 11.7), FVector(48, 250, 14) },
			{ TEXT("m1_approach"), FVector(2, -306, 1.7), FVector(0, -200, 9) },
			{ TEXT("m2_gate"), FVector(-6, -228, 1.7), FVector(0, -200, 10) },
			{ TEXT("m3_court"), FVector(10, -192, 2.0), FVector(-4, -140, 4) },
			{ TEXT("m4_boulevard"), FVector(-6, -130, 1.7), FVector(0, -60, 6) },
			{ TEXT("m5_ring"), FVector(18, -32, 2.0), FVector(-4, 6, 6) },
			{ TEXT("m6_ramp"), FVector(30, -3, 1.8), FVector(80, 2, 10) },
			{ TEXT("m7_terraces"), FVector(80, 6, 11.7), FVector(80, 90, 14) },
			{ TEXT("m8_north_leg"), FVector(70, 114, 11.7), FVector(0, 116, 13) },
			{ TEXT("m9_bridge"), FVector(0, 124, 11.7), FVector(0, 200, 18) },
			{ TEXT("m10_crown"), FVector(24, 168, 13.0), FVector(0, 205, 16) },
			{ TEXT("m11_aerial"), FVector(160, -260, 140), FVector(10, 0, 0) },
		};
		Do(8.0f, []() {});
		for (const FView& V : Views)
		{
			const FView Copy = V;
			Act([=]() { Cam(Copy.Eye, Copy.At); });
			// (a view far from the last one hitches while its district comes in: a still taken sooner showed the next view)
			Snap(2.6f, Copy.Name);
			// how fast this view draws: frames counted over the second after the still (the engine's running average
			// carried the hitch of arriving somewhere new, and read 2 fps for views that draw at 90)
			static uint64 PerfFrame = 0;
			static double PerfTime = 0.0;
			Act([]() { PerfFrame = GFrameCounter; PerfTime = FPlatformTime::Seconds(); });
			Do(1.0f, [Copy]()
			{
				const double Took = FPlatformTime::Seconds() - PerfTime;
				UE_LOG(LogShatteredOrbit, Log, TEXT("Perf: %s %.1f fps"), Copy.Name, Took > 0.0 ? double(GFrameCounter - PerfFrame) / Took : 0.0);
			});
		}
		// the Altered, lined up in the plaza; the Colossus on the Crown
		Act([=]()
		{
			Pose(ASORemnant::StaticClass(), FVector(-6, -26, 0), 180.0f);
			Pose(ASOVeilborn::StaticClass(), FVector(-2, -26, 0), 180.0f);
			Pose(ASOBulwark::StaticClass(), FVector(3, -26, 0), 180.0f);
			Pose(ASOEnemy::StaticClass(), FVector(8, -26, 0), 180.0f);
			Pose(ASOColossus::StaticClass(), FVector(6, 225, 10), 190.0f);
		});
		Act([=]() { Cam(FVector(1, -35, 1.8), FVector(1, -26, 1.2)); });
		Snap(2.5f, TEXT("m12_altered"));
		Act([=]() { Cam(FVector(24, 186, 12.0), FVector(6, 225, 15)); });
		Snap(1.5f, TEXT("m13_colossus"));
		// the nav mesh: a walkable path from the entry to the crown, and how much of the route has nav under it
		// (with every barrier open: a closed one cuts the nav mesh, as it should)
		Act([this]()
		{
			for (TActorIterator<ASOOperationBarrier> It(GetWorld()); It; ++It)
			{
				It->SetActorTickEnabled(false);
				It->SetOpen(true);
			}
		});
		Do(5.0f, []() {});
		// (the nav mesh is built as the level runs, and there is a lot of walked ground: wait for it to finish, up to two
		// minutes, or a leg in the last district to be built reads as broken)
		for (int32 i = 0; i < 14; ++i)
		{
			Do(1.0f, []() {}, [this]()
			{
				UNavigationSystemV1* N = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
				return !N || !N->IsNavigationBuildInProgress();
			});
		}
		Act([this]()
		{
			const UNavigationSystemV1* N = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
			UE_LOG(LogShatteredOrbit, Log, TEXT("Nav: %d build tasks left when the legs are checked"), N ? N->GetNumRemainingBuildTasks() : -1);
		});
		Act([this]()
		{
			UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
			if (!Nav || !Nav->GetDefaultNavDataInstance(FNavigationSystem::DontCreate))
			{
				UE_LOG(LogShatteredOrbit, Warning, TEXT("Nav: no nav mesh"));
				return;
			}
			// (world cm: X = N, Y = E) the whole way from the landing pad, leg by leg, so a break names its district
			struct FLeg { const TCHAR* Name; FVector From, To; };
			const FLeg Legs[] = {
				{ TEXT("pad -> gatehouse"), FVector(-229000, 0, 50), FVector(-196400, 0, 50) },
				{ TEXT("gatehouse -> yard"), FVector(-196400, 0, 50), FVector(-190000, 0, 50) },
				{ TEXT("yard -> alley -> forecourt"), FVector(-190000, 0, 50), FVector(-161500, 0, 50) },
				{ TEXT("forecourt -> rotunda"), FVector(-161500, 0, 50), FVector(-147500, 600, 50) },
				{ TEXT("rotunda -> gallery (the escalator)"), FVector(-147500, 600, 50), FVector(-156000, -1500, 550) },
				{ TEXT("rotunda -> loading yard"), FVector(-147500, 600, 50), FVector(-128000, 0, 50) },
				{ TEXT("yard -> ticket hall"), FVector(-128000, 0, 50), FVector(-122000, 0, -550) },
				{ TEXT("hall -> platform -> tunnel"), FVector(-122000, 0, -550), FVector(-106000, 0, -670) },
				{ TEXT("platform -> a track bed"), FVector(-116000, 0, -550), FVector(-116000, 750, -670) },
				{ TEXT("tunnel (round the fall) -> canal"), FVector(-106000, 0, -670), FVector(-86000, 0, -450) },
				{ TEXT("canal -> spillway top"), FVector(-86000, 0, -450), FVector(-55500, 4500, 50) },
				{ TEXT("spillway -> old approach"), FVector(-55500, 4500, 50), FVector(-31000, 0, 50) },
				{ TEXT("old approach -> crown"), FVector(-30600, 200, 50), FVector(15000, 0, 1050) },
				// (the last one in pieces, so a break names its place)
				{ TEXT("ring -> ramp top"), FVector(-2000, 0, 50), FVector(0, 7600, 1050) },
				{ TEXT("ramp top -> north deck"), FVector(0, 8000, 1050), FVector(11400, 4000, 1050) },
				{ TEXT("north deck -> bridge"), FVector(11400, 4000, 1050), FVector(15000, 0, 1050) },
			};
			for (const FLeg& Leg : Legs)
			{
				const UNavigationPath* Path = Nav->FindPathToLocationSynchronously(GetWorld(), Leg.From, Leg.To);
				const bool bWhole = Path && Path->IsValid() && !Path->IsPartial();
				UE_LOG(LogShatteredOrbit, Log, TEXT("Nav: %s %s (%d points, %.0f m%s)"), Leg.Name, bWhole ? TEXT("found") : TEXT("NOT FOUND"),
					Path ? Path->PathPoints.Num() : 0, Path ? Path->GetPathLength() / 100.0f : 0.0f, Path && Path->IsPartial() ? TEXT(", partial") : TEXT(""));
				if (!bWhole && Path && Path->PathPoints.Num() > 0)
				{
					// where it stops (plan metres): the break is just past this
					const FVector End = Path->PathPoints.Last();
					UE_LOG(LogShatteredOrbit, Warning, TEXT("Nav:   it stops at E %.1f N %.1f z %.1f"), End.Y / 100.0f, End.X / 100.0f, End.Z / 100.0f);
				}
			}
			int32 On = 0, Total = 0;
			for (float N = -229000.0f; N <= 22000.0f; N += 2000.0f)
			{
				for (const float E : { -1000.0f, 0.0f, 1000.0f, 8000.0f })
				{
					FNavLocation L;
					++Total;
					On += Nav->ProjectPointToNavigation(FVector(N, E, 500.0f), L, FVector(200.0f, 200.0f, 1200.0f)) ? 1 : 0;
				}
			}
			UE_LOG(LogShatteredOrbit, Log, TEXT("Nav: %d of %d probes along the route have nav"), On, Total);
			// every creature of every wave has a floor to stand on where the plan puts it
			for (TActorIterator<ASOOperation> It(GetWorld()); It; ++It)
			{
				TArray<FString> Problems;
				It->AuditSpawns(Problems);
				for (const FString& Problem : Problems)
				{
					UE_LOG(LogShatteredOrbit, Warning, TEXT("Operation audit: no floor for %s"), *Problem);
				}
			}
		});
		Do(0.5f, []() {});
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 10 || Set == 11)
	{
		// The holds (files g_<body>_<gun>_<n>): every gun in the hands of one body (10 = male, 11 = female), close on
		// the firing hand, the support hand and from above in third person, the first-person view, then jogging and
		// sprinting from the side. For checking that the fingers close on every grip and nothing passes through.
		const FString Body = Set == 10 ? TEXT("male") : TEXT("female");
		static const TCHAR* Guns[] = {
			TEXT("auto"), TEXT("pulse"), TEXT("scout"), TEXT("handcannon"), TEXT("shotgun"), TEXT("sniper"), TEXT("smg"), TEXT("sidearm"),
			TEXT("energy"), TEXT("hmg"), TEXT("rocket"), TEXT("rifle"), TEXT("carbine"), TEXT("dmr"), TEXT("ksmg"), TEXT("bolt"), TEXT("pistol"),
			TEXT("revolver"), TEXT("pump"), TEXT("spitter"), TEXT("bile"), TEXT("brood"), TEXT("vr_rifle"), TEXT("vr_sniper"), TEXT("vr_smg"),
			TEXT("vr_shotgun"), TEXT("vr_lmg"), TEXT("vr_handcannon"), TEXT("vr_pistol"), TEXT("vr_fusion"), TEXT("vr_rocket") };
		auto EquipGun = [Hero](const FString& Arch)
		{
			if (ASOCharacter* H = Hero())
			{
				FRandomStream Rng(FCrc::StrCrc32(*Arch));
				H->EquipInstance(USOLootLibrary::MakeWeapon(*Arch, 2, 20, Rng));
			}
		};
		// a camera close on the held gun (yaw relative to the facing: +90 = from the character's right)
		auto Close = [this, Hero](float Yaw, float Distance, float Height, int32 On = 0)
		{
			ASOCharacter* H = Hero();
			if (!H)
			{
				return;
			}
			if (!CaptureCamera)
			{
				CaptureCamera = GetWorld()->SpawnActor<ACameraActor>();
			}
			FVector Focus = H->GetActorLocation() + FVector(0, 0, 40.0f);
			if (const ASOWeapon* W = H->GetWeapon())
			{
				if (const USOGunRigComponent* Rig = W->GetRig())
				{
					// 0 = the whole hold, 1 = the firing hand on the grip, 2 = the support hand
					Focus = On == 1 ? Rig->GetComponentLocation() - Rig->GetForwardVector() * 1.0f - Rig->GetUpVector() * 5.0f
						: (On == 2 ? H->GetMesh()->GetBoneLocation(TEXT("hand_L")) : Rig->GetComponentLocation() + Rig->GetForwardVector() * 12.0f);
				}
			}
			const FRotator Around(0.0f, H->GetActorRotation().Yaw + Yaw, 0.0f);
			const FVector Eye = Focus + Around.Vector() * Distance + FVector(0, 0, Height);
			CaptureCamera->SetActorLocationAndRotation(Eye, (Focus - Eye).Rotation());
			if (ACameraActor* Cam = Cast<ACameraActor>(CaptureCamera)) { Cam->GetCameraComponent()->SetFieldOfView(On == 0 ? 50.0f : 34.0f); }
			SetViewTarget(CaptureCamera);
		};
		TSharedRef<FTransform> Start = MakeShared<FTransform>();
		auto Back = [Hero, Start, this]()
		{
			if (ASOCharacter* H = Hero())
			{
				CaptureMove = FVector2D::ZeroVector;
				H->HandleSprintReleased();
				H->TeleportTo(Start->GetLocation(), Start->Rotator());
				H->GetCharacterMovement()->StopMovementImmediately();
				SetControlRotation(Start->Rotator());
			}
		};
		Do(6.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			if (USOInventoryComponent* Inv = SOFindInventory(this)) { Inv->SetBody(*Body); }
			if (ASOCharacter* H = Hero())
			{
				SetControlRotation(FRotator(0.0f, H->GetActorRotation().Yaw + 90.0f, 0.0f));   // the open side of the range
				*Start = FTransform(FRotator(0.0f, H->GetActorRotation().Yaw + 90.0f, 0.0f), H->GetActorLocation());
			}
		});
		Do(1.0f, [=]() { Back(); });
		for (const TCHAR* G : Guns)
		{
			const FString A = G;
			Do(0.3f, [=]() { EquipGun(A); View(ESOViewMode::ThirdPerson); });
			Do(0.9f, [=]() { Close(80.0f, 60.0f, 6.0f, 1); });
			Snap(0.15f, FString::Printf(TEXT("g_%s_%s_1_right"), *Body, *A));
			Act([=]() { Close(-80.0f, 60.0f, 6.0f, 2); });
			Snap(0.15f, FString::Printf(TEXT("g_%s_%s_2_left"), *Body, *A));
			Act([=]() { Close(55.0f, 45.0f, -55.0f, 0); });
			Snap(0.15f, FString::Printf(TEXT("g_%s_%s_3_front"), *Body, *A));
			Act([=]() { Close(-125.0f, 55.0f, 22.0f, 1); });
			Snap(0.15f, FString::Printf(TEXT("g_%s_%s_7_thumb"), *Body, *A));
			Act([=, this]() { View(ESOViewMode::FirstPerson); if (ASOCharacter* H = Hero()) { SetViewTarget(H); } });
			Snap(0.5f, FString::Printf(TEXT("g_%s_%s_4_fp"), *Body, *A));
			Act([=, this]() { View(ESOViewMode::ThirdPerson); CaptureMove = FVector2D(0.0f, 1.0f); });
			Do(0.8f, [=]() { Close(90.0f, 150.0f, 15.0f); });
			Snap(0.0f, FString::Printf(TEXT("g_%s_%s_5_jog"), *Body, *A));
			Act([=]() { if (ASOCharacter* H = Hero()) { H->HandleSprintPressed(); } });
			Do(0.8f, [=]() { Close(90.0f, 150.0f, 15.0f); });
			Snap(0.0f, FString::Printf(TEXT("g_%s_%s_6_sprint"), *Body, *A));
			Do(0.05f, [=]() { Back(); });
		}
		// the loadout worn: each slot in hand in turn, the other two on the back / at the hip (files h_<body>_<slot>_<view>)
		for (int32 Slot = 0; Slot < 3; ++Slot)
		{
			Do(0.4f, [=, this]()
			{
				if (ASOCharacter* H = Hero())
				{
					if (Slot == 0) { H->HandleWeapon1(); } else if (Slot == 1) { H->HandleWeapon2(); } else { H->HandleWeapon3(); }
					if (USOInventoryComponent* Inv = SOFindInventory(this)) { Inv->SelectSlot(Slot); }
					View(ESOViewMode::ThirdPerson);
				}
			});
			Do(1.6f, [=]() { Orbit(180.0f, 230.0f, 30.0f); });
			Snap(0.2f, FString::Printf(TEXT("h_%s_%d_1_back"), *Body, Slot));
			Act([=]() { Orbit(235.0f, 230.0f, 30.0f); });
			Snap(0.2f, FString::Printf(TEXT("h_%s_%d_2_backright"), *Body, Slot));
			Act([=]() { Orbit(60.0f, 230.0f, 20.0f); });
			Snap(0.2f, FString::Printf(TEXT("h_%s_%d_3_frontright"), *Body, Slot));
			Act([=]() { Orbit(-60.0f, 230.0f, 20.0f); });
			Snap(0.2f, FString::Printf(TEXT("h_%s_%d_4_frontleft"), *Body, Slot));
		}
		Do(0.5f, []() {});
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 14 || Set == 15)
	{
		// The body in motion (files m_<body>_<n>): in slow motion from the side, a turn on the spot (the feet stay), a
		// jump at take-off, at the top and coming down, a vault over a low wall, a mantle onto a 2 m ledge and a climb
		// up a 3.3 m one. For checking that the pose follows the motion and the hands land on the edges.
		const FString Body = Set == 14 ? TEXT("male") : TEXT("female");
		TSharedRef<FTransform> Start = MakeShared<FTransform>();
		TSharedRef<TArray<TWeakObjectPtr<AActor>>> Walls = MakeShared<TArray<TWeakObjectPtr<AActor>>>();
		auto Slow = [this](float Rate) { UGameplayStatics::SetGlobalTimeDilation(this, Rate); };
		// a block in front of where the character starts: Near cm ahead, Deep cm deep, High cm high
		auto Wall = [this, Start, Walls](float Near, float Deep, float High)
		{
			// (3 m wide: the camera sees the body past its end)
			AStaticMeshActor* A = GetWorld()->SpawnActor<AStaticMeshActor>();
			UStaticMeshComponent* M = A->GetStaticMeshComponent();
			M->SetMobility(EComponentMobility::Movable);
			M->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			M->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
			const FVector Fwd = Start->GetRotation().GetForwardVector();
			const float Floor = static_cast<float>(Start->GetLocation().Z) - 90.0f;
			A->SetActorLocationAndRotation(FVector(Start->GetLocation().X, Start->GetLocation().Y, Floor + High * 0.5f) + Fwd * (Near + Deep * 0.5f), Start->GetRotation());
			A->SetActorScale3D(FVector(Deep / 100.0f, 3.0f, High / 100.0f));
			Walls->Add(A);
		};
		auto Reset = [this, Hero, Start, Walls, Slow]()
		{
			Slow(1.0f);
			for (const TWeakObjectPtr<AActor>& W : *Walls)
			{
				if (W.IsValid())
				{
					W->Destroy();
				}
			}
			Walls->Reset();
			if (ASOCharacter* H = Hero())
			{
				CaptureMove = FVector2D::ZeroVector;
				H->HandleSprintReleased();
				H->HandleJumpReleased();
				H->TeleportTo(Start->GetLocation(), Start->Rotator());
				H->GetCharacterMovement()->StopMovementImmediately();
				SetControlRotation(Start->Rotator());
			}
		};
		// from the character's right, level with the chest, looking at a point Ahead cm in front of the start
		auto Side = [this, Start](float Ahead, float Up, float Distance, float YawOff = 0.0f)
		{
			if (!CaptureCamera)
			{
				CaptureCamera = GetWorld()->SpawnActor<ACameraActor>();
			}
			const FVector Focus = Start->GetLocation() + Start->GetRotation().GetForwardVector() * Ahead + FVector(0, 0, Up);
			const FVector Eye = Focus + FRotator(0.0f, Start->Rotator().Yaw + 90.0f + YawOff, 0.0f).Vector() * Distance + FVector(0, 0, 25.0f);
			CaptureCamera->SetActorLocationAndRotation(Eye, (Focus - Eye).Rotation());
			if (ACameraActor* Cam = Cast<ACameraActor>(CaptureCamera)) { Cam->GetCameraComponent()->SetFieldOfView(50.0f); }
			SetViewTarget(CaptureCamera);
		};
		Do(6.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			if (USOInventoryComponent* Inv = SOFindInventory(this)) { Inv->SetBody(*Body); }
			if (ASOCharacter* H = Hero())
			{
				*Start = FTransform(FRotator(0.0f, H->GetActorRotation().Yaw + 90.0f, 0.0f), H->GetActorLocation());
				View(ESOViewMode::ThirdPerson);
			}
		});
		Do(1.0f, [=]() { Reset(); });
		// 1. a turn on the spot: the aim goes 40 degrees round, the feet stay
		Do(1.0f, [=]() { Side(0.0f, 0.0f, 300.0f, -55.0f); });
		Snap(0.3f, FString::Printf(TEXT("m_%s_1_stand"), *Body));
		Act([=, this]() { SetControlRotation(FRotator(0.0f, Start->Rotator().Yaw + 40.0f, 0.0f)); });
		Snap(0.6f, FString::Printf(TEXT("m_%s_2_turned"), *Body));
		Do(0.1f, [=]() { Reset(); });
		// 2. a jump: off the ground, at the top, coming down
		Do(0.6f, [=]() { Side(0.0f, 40.0f, 380.0f, -55.0f); Slow(0.2f); if (ASOCharacter* H = Hero()) { H->HandleJumpPressed(); } });
		Snap(0.07f, FString::Printf(TEXT("m_%s_3_takeoff"), *Body));
		Snap(0.25f, FString::Printf(TEXT("m_%s_4_top"), *Body));
		Snap(0.24f, FString::Printf(TEXT("m_%s_5_down"), *Body));
		Snap(0.07f, FString::Printf(TEXT("m_%s_5b_land"), *Body), [Hero]() { const ASOCharacter* H = Hero(); return H && H->GetCharacterMovement()->IsMovingOnGround(); });
		Do(0.3f, [=]() { Reset(); });
		// 2b. crouched, then the slow walk, the run and the sprint from the side
		Do(0.5f, [=]() { if (ASOCharacter* H = Hero()) { H->Crouch(); } Side(0.0f, 0.0f, 300.0f, -55.0f); });
		Snap(0.6f, FString::Printf(TEXT("m_%s_12_crouch"), *Body));
		Act([=, this]() { CaptureMove = FVector2D(0.0f, 0.34f); });
		Do(1.1f, [=]() { Orbit(80.0f, 300.0f, 10.0f); });
		Snap(0.0f, FString::Printf(TEXT("m_%s_13_crouch_walk"), *Body));
		// ...and through the player's own eyes: standing for comparison, then crouched still and moving
		Act([=, this]() { CaptureMove = FVector2D::ZeroVector; if (ASOCharacter* H = Hero()) { H->UnCrouch(); H->SetViewMode(ESOViewMode::FirstPerson); SetViewTarget(H); } });
		Snap(0.9f, FString::Printf(TEXT("m_%s_13a_fp_stand"), *Body));
		Act([=]() { if (ASOCharacter* H = Hero()) { H->Crouch(); } });
		Snap(0.9f, FString::Printf(TEXT("m_%s_13b_fp_crouch"), *Body));
		Act([=, this]() { CaptureMove = FVector2D(0.0f, 1.0f); });
		Snap(0.7f, FString::Printf(TEXT("m_%s_13c_fp_crouch_walk"), *Body));
		Act([=, this]() { CaptureMove = FVector2D::ZeroVector; if (ASOCharacter* H = Hero()) { H->SetViewMode(ESOViewMode::ThirdPerson); } });
		Do(0.1f, [=]() { if (ASOCharacter* H = Hero()) { H->UnCrouch(); } Reset(); });
		for (int32 Pace = 0; Pace < 5; ++Pace)
		{
			// (the last two: a strafe to the right and the run again, both seen from behind: the waist and the track)
			static const TCHAR* Names[5] = { TEXT("14_stroll"), TEXT("15_run"), TEXT("16_sprint"), TEXT("17_strafe"), TEXT("18_run_behind") };
			Do(0.5f, [=, this]()
			{
				CaptureMove = Pace == 3 ? FVector2D(1.0f, 0.0f) : FVector2D(0.0f, Pace == 0 ? 0.34f : 1.0f);
				if (ASOCharacter* H = Hero(); H && Pace == 2) { H->HandleSprintPressed(); }
			});
			for (int32 Take = 0; Take < 3; ++Take)
			{
				Do(Take == 0 ? 1.0f : (Pace == 0 ? 0.26f : 0.12f), [=]() { Orbit(Pace >= 3 ? 180.0f : 80.0f, 520.0f, 10.0f); });
				Snap(0.0f, FString::Printf(TEXT("m_%s_%s_%d"), *Body, Names[Pace], Take));
			}
			Do(0.1f, [=]() { Reset(); });
		}
		// 3. a vault over a low wall at a sprint
		Do(0.5f, [=, this]() { Wall(330.0f, 40.0f, 90.0f); Side(350.0f, 40.0f, 330.0f, -35.0f); Slow(0.2f); CaptureMove = FVector2D(0.0f, 1.0f); if (ASOCharacter* H = Hero()) { H->HandleSprintPressed(); } });
		Snap(0.0f, FString::Printf(TEXT("m_%s_6_vault_a"), *Body), [Hero]() { const ASOCharacter* H = Hero(); return H && H->GetSOMovement()->GetMantleAlpha() > 0.3f; });
		Snap(0.0f, FString::Printf(TEXT("m_%s_7_vault_b"), *Body), [Hero]() { const ASOCharacter* H = Hero(); return H && (H->GetSOMovement()->GetMantleAlpha() > 0.6f || !H->GetSOMovement()->IsMantling()); });
		Do(0.3f, [=]() { Reset(); });
		// 4. a mantle onto a 2 m ledge
		Do(0.5f, [=, this]() { Wall(170.0f, 300.0f, 200.0f); Side(150.0f, 150.0f, 400.0f); Slow(0.2f); CaptureMove = FVector2D(0.0f, 1.0f); if (ASOCharacter* H = Hero()) { H->HandleJumpPressed(); } });
		Snap(0.0f, FString::Printf(TEXT("m_%s_8_mantle_a"), *Body), [Hero]() { const ASOCharacter* H = Hero(); return H && H->GetSOMovement()->GetMantleAlpha() > 0.3f; });
		Snap(0.0f, FString::Printf(TEXT("m_%s_9_mantle_b"), *Body), [Hero]() { const ASOCharacter* H = Hero(); return H && (H->GetSOMovement()->GetMantleAlpha() > 0.55f || !H->GetSOMovement()->IsMantling()); });
		Do(0.3f, [=]() { Reset(); });
		// 5. a climb up a 3.3 m ledge
		Do(0.5f, [=, this]() { Wall(170.0f, 300.0f, 330.0f); Side(150.0f, 230.0f, 520.0f); Slow(0.2f); CaptureMove = FVector2D(0.0f, 1.0f); if (ASOCharacter* H = Hero()) { H->HandleJumpPressed(); } });
		Snap(0.0f, FString::Printf(TEXT("m_%s_10_climb_a"), *Body), [Hero]() { const ASOCharacter* H = Hero(); return H && H->GetSOMovement()->GetMantleAlpha() > 0.22f; });
		Snap(0.0f, FString::Printf(TEXT("m_%s_11_climb_b"), *Body), [Hero]() { const ASOCharacter* H = Hero(); return H && (H->GetSOMovement()->GetMantleAlpha() > 0.6f || !H->GetSOMovement()->IsMantling()); });
		Do(0.3f, [=]() { Reset(); });
		Do(0.5f, []() {});
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 12 || Set == 13)
	{
		// The loadout worn (files w_<body>_<loadout>_<slot in hand>_<view>): three loadouts (three long guns; a rifle,
		// a sidearm and a launcher; the Void Requiem set), each slot in hand in turn, from behind, three-quarter and
		// the right side: every worn gun in a place of its own, nothing stacked.
		const FString Body = Set == 12 ? TEXT("male") : TEXT("female");
		static const TCHAR* Loadouts[3][3] = {
			{ TEXT("rifle"), TEXT("shotgun"), TEXT("hmg") },
			{ TEXT("auto"), TEXT("sidearm"), TEXT("rocket") },
			{ TEXT("vr_rifle"), TEXT("vr_handcannon"), TEXT("vr_lmg") } };
		Do(6.0f, [=, this]()
		{
			ConsoleCommand(TEXT("DisableAllScreenMessages"));
			if (USOInventoryComponent* Inv = SOFindInventory(this)) { Inv->SetBody(*Body); }
			if (ASOCharacter* H = Hero()) { SetControlRotation(FRotator(0.0f, H->GetActorRotation().Yaw + 90.0f, 0.0f)); }
		});
		for (int32 L = 0; L < 3; ++L)
		{
			Do(0.6f, [=, this]()
			{
				if (USOInventoryComponent* Inv = SOFindInventory(this))
				{
					for (const TCHAR* Arch : Loadouts[L])
					{
						FRandomStream Rng(FCrc::StrCrc32(Arch));
						Inv->Equip(Inv->AddWeapon(USOLootLibrary::MakeWeapon(Arch, 2, 20, Rng), false).Uid);
					}
				}
			});
			for (int32 Slot = 0; Slot < 3; ++Slot)
			{
				Do(0.4f, [=, this]()
				{
					if (USOInventoryComponent* Inv = SOFindInventory(this)) { Inv->SelectSlot(Slot); }
					View(ESOViewMode::ThirdPerson);
				});
				Do(1.4f, [=]() { Orbit(180.0f, 260.0f, 30.0f); });
				Snap(0.2f, FString::Printf(TEXT("w_%s_%d_%d_1_back"), *Body, L, Slot));
				Act([=]() { Orbit(232.0f, 260.0f, 30.0f); });
				Snap(0.2f, FString::Printf(TEXT("w_%s_%d_%d_2_quarter"), *Body, L, Slot));
				Act([=]() { Orbit(270.0f, 260.0f, 10.0f); });
				Snap(0.2f, FString::Printf(TEXT("w_%s_%d_%d_3_side"), *Body, L, Slot));
			}
		}
		Do(0.5f, []() {});
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 4)
	{
		// Nexus Prime (L_Nexus): the start, street level in three districts, a gate, aerials by day and at night.
		// Plan metres (E, N) -> world (X = N, Y = E); each view waits for Nanite / Lumen to settle.
		auto CityView = [this](double E, double N, double Z, float Yaw, float Pitch, float Fov)
		{
			if (!CaptureCamera)
			{
				CaptureCamera = GetWorld()->SpawnActor<ACameraActor>();
			}
			CaptureCamera->SetActorLocationAndRotation(FVector(N * 100.0, E * 100.0, Z * 100.0), FRotator(Pitch, Yaw, 0.0f));
			if (ACameraActor* Cam = Cast<ACameraActor>(CaptureCamera))
			{
				Cam->GetCameraComponent()->SetFieldOfView(Fov);
			}
			SetViewTarget(CaptureCamera);
		};
		auto Hour = [this](float H) { if (USOTimeOfDaySubsystem* T = GetWorld()->GetSubsystem<USOTimeOfDaySubsystem>()) { T->SetHour(H); T->SetPaused(true); } };
		struct FCityShot { const TCHAR* Name; double E, N, Z, Yaw, Pitch, Fov; float Hour; };
		static const FCityShot Shots[] = {
			{ TEXT("n1_spire_plaza"), 0, -330, 1.8, 0, 8, 80, 15.5f },
			{ TEXT("n2_market_street"), -2394, 0, 1.8, 0, 2, 80, 15.5f },
			{ TEXT("n3_core_avenue"), 0, -900, 1.8, 0, 6, 80, 15.5f },
			{ TEXT("n4_research"), 1500, 1100, 1.8, 90, 4, 80, 15.5f },
			{ TEXT("n5_south_gate"), 0, -2850, 2.0, 180, 6, 80, 15.5f },
			{ TEXT("n6_aerial_core"), -900, -1400, 420, 35, -22, 70, 15.5f },
			{ TEXT("n7_aerial_city"), 0, -5200, 1300, 0, -16, 70, 15.5f },
			{ TEXT("n8_rail_viaduct"), -1200, -250, 1.8, 0, 8, 80, 15.5f },
			{ TEXT("n11_refuge_park"), 0, -1600, 40, 180, -18, 80, 15.5f },
			// street level at the places the dressing made (tools/city/nexus_dress.py, data of 2026-11-07)
			{ TEXT("v1_shop_street"), -2042.2, 314.2, 1.7, -160.7, 4.0, 80, 14.5f },
			{ TEXT("v2_apartments"), 1514.5, -708.4, 1.7, 57.1, 8.0, 80, 14.5f },
			{ TEXT("v3_loading_docks"), -2534.9, -2328.8, 2.5, 48.4, -2.0, 80, 14.5f },
			{ TEXT("v4_office_lobby"), -398.1, 1081.3, 1.7, 131.2, 12.0, 80, 14.5f },
			{ TEXT("v5_abandoned"), 3779.8, -2275.9, 1.7, 168.0, 2.0, 80, 14.5f },
			{ TEXT("v6_fire_station"), -548.9, -2774.7, 1.7, 131.2, 3.0, 80, 14.5f },
			{ TEXT("v7_building_site"), -3941.4, 500.3, 1.7, 118.4, 14.0, 80, 14.5f },
			{ TEXT("v8_car_park"), -50.7, 2026.4, 2.5, -63.4, -4.0, 80, 14.5f },
			{ TEXT("v9_checkpoint"), 0.0, 2096.1, 1.8, 180.0, 2.0, 80, 14.5f },
			{ TEXT("v10_crew_site"), -1850.3, -996.9, 1.8, -11.8, -3.0, 80, 14.5f },
			{ TEXT("n9_night_core"), -900, -1400, 420, 35, -22, 70, 21.5f },
			{ TEXT("n10_night_street"), 0, -900, 1.8, 0, 6, 80, 21.5f },
		};
		Do(8.0f, [=, this]() { Look(0.0f); ConsoleCommand(TEXT("DisableAllScreenMessages")); });
		Snap(0.5f, TEXT("n0_start"));
		for (const FCityShot& S : Shots)
		{
			const FCityShot Copy = S;
			Do(0.2f, [=]() { Hour(Copy.Hour); CityView(Copy.E, Copy.N, Copy.Z, float(Copy.Yaw), float(Copy.Pitch), float(Copy.Fov)); });
			Snap(6.0f, Copy.Name);
		}
		// the weather (USOWeatherSubsystem): each state set at once, the streets soaked for the wet ones
		struct FWeatherShot { const TCHAR* Name; ESOWeather Weather; float Wet; double E, N, Z, Yaw, Pitch; };
		static const FWeatherShot WeatherShots[] = {
			{ TEXT("w1_rain_avenue"), ESOWeather::Rain, 0.9f, 0, -900, 1.8, 0, 4 },
			{ TEXT("w2_storm_aerial"), ESOWeather::Storm, 1.0f, -900, -1400, 420, 35, -22 },
			{ TEXT("w3_fog_market"), ESOWeather::Fog, 0.3f, -2394, 0, 1.8, 0, 2 },
			{ TEXT("w4_windy_street"), ESOWeather::Windy, 0.0f, -2042.2, 314.2, 1.7, -160.7, -8 },
			{ TEXT("w5_steam_crew_site"), ESOWeather::Rain, 0.8f, -1850.3, -996.9, 1.8, -11.8, -3 },
			{ TEXT("w6_smoke_industry"), ESOWeather::Overcast, 0.2f, 2216.4, -2664.4, 35.0, 45.0, 2 },
		};
		auto Weather = [this](ESOWeather W, float Wet) { if (USOWeatherSubsystem* S = GetWorld()->GetSubsystem<USOWeatherSubsystem>()) { S->bAutomatic = false; S->SetWeather(W, 0.0f); S->SetWetness(Wet); } };
		for (const FWeatherShot& S : WeatherShots)
		{
			const FWeatherShot Copy = S;
			Do(0.2f, [=]() { Hour(14.5f); Weather(Copy.Weather, Copy.Wet); CityView(Copy.E, Copy.N, Copy.Z, float(Copy.Yaw), float(Copy.Pitch), 80.0f); });
			Snap(7.0f, Copy.Name);
		}
		Do(0.5f, []() {});
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 3)
	{
		// Head study: both bodies, as worn and bald (hair and coat off), from eight angles at 75 cm with a 30 degree
		// lens: the same framing the MetaHuman reference shots use.
		auto HeadView = [this, Hero](float Yaw, float Pitch)
		{
			ASOCharacter* H = Hero();
			if (!H)
			{
				return;
			}
			if (!CaptureCamera)
			{
				CaptureCamera = GetWorld()->SpawnActor<ACameraActor>();
			}
			const FVector Focus = H->GetMesh()->GetBoneLocation(TEXT("head")) + FVector(0, 0, 6.0f);
			const FRotator Around(Pitch, H->GetActorRotation().Yaw + Yaw, 0.0f);
			const FVector Eye = Focus + Around.Vector() * 75.0f;
			CaptureCamera->SetActorLocationAndRotation(Eye, (Focus - Eye).Rotation());
			if (ACameraActor* Cam = Cast<ACameraActor>(CaptureCamera))
			{
				Cam->GetCameraComponent()->SetFieldOfView(50.9f);   // 30 degrees vertically at 16:9, as the reference shots
			}
			SetViewTarget(CaptureCamera);
		};
		struct FView { const TCHAR* Name; float Yaw; float Pitch; };
		static const FView Views[] = { { TEXT("a_front"), 0, 0 }, { TEXT("b_3q_left"), 45, 0 }, { TEXT("c_profile_left"), 90, 0 },
			{ TEXT("d_back_3q_left"), 135, 0 }, { TEXT("e_back"), 180, 0 }, { TEXT("f_3q_right"), -45, 0 }, { TEXT("g_profile_right"), -90, 0 },
			{ TEXT("h_above"), 20, 40 } };
		Do(4.0f, [=, this]() { Look(0.0f); View(ESOViewMode::ThirdPerson); if (ASOWeapon* W = Weapon()) { W->SetActorHiddenInGame(true); } });
		for (const TCHAR* Sex : { TEXT("male"), TEXT("female") })
		{
			for (int32 Bald = 0; Bald < 2; ++Bald)
			{
				const FString SexName(Sex);
				Act([=, this]()
				{
					if (USOInventoryComponent* Inv = SOFindInventory(this)) { Inv->SetBody(FName(*SexName)); }
				});
				Do(0.8f, [=, this]()
				{
					if (ASOCharacter* H = Hero())
					{
						FSOOutfit O = H->GetOutfit();
						if (Bald)
						{
							O.Set(TEXT("hair"), TEXT("none"));
							O.Set(TEXT("outer"), TEXT("none"));
							O.Set(TEXT("head"), TEXT("none"));
						}
						H->SetOutfit(O);
						if (ASOWeapon* W = Weapon()) { W->SetActorHiddenInGame(true); }
					}
				});
				for (const FView& V : Views)
				{
					const FString Name = FString::Printf(TEXT("head_%s_%s_%s"), Sex, Bald ? TEXT("bald") : TEXT("worn"), V.Name);
					const float Yaw = V.Yaw, Pitch = V.Pitch;
					Do(0.6f, [=]() { HeadView(Yaw, Pitch); });
					Snap(0.3f, Name);
				}
			}
		}
		Do(0.5f, []() {});
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 8)
	{
		// In motion, both bodies in their outfits (files c_<body>_*): jog, sprint, slide, jump from the side and behind,
		// a third-person reload, a weapon swap, an idle variation.
		TSharedRef<FTransform> Start = MakeShared<FTransform>();
		auto Reset = [=, this]()
		{
			CaptureMove = FVector2D::ZeroVector;
			if (ASOCharacter* H = Hero())
			{
				H->HandleSprintReleased();
				H->HandleCrouchReleased();
				H->TeleportTo(Start->GetLocation(), Start->Rotator());
				H->GetCharacterMovement()->StopMovementImmediately();
				SetControlRotation(Start->Rotator());
				SetViewTarget(H);
			}
		};
		Do(4.0f, [=, this]()
		{
			View(ESOViewMode::ThirdPerson);
			if (ASOCharacter* H = Hero())
			{
				SetControlRotation(FRotator(0.0f, H->GetActorRotation().Yaw + 90.0f, 0.0f));   // the open side of the range
				*Start = FTransform(FRotator(0.0f, H->GetActorRotation().Yaw + 90.0f, 0.0f), H->GetActorLocation());
			}
		});
		for (const TCHAR* Body : { TEXT("male"), TEXT("female") })
		{
			const FString B = Body;
			Act([=, this]() { if (USOInventoryComponent* Inv = SOFindInventory(this)) { Inv->SetBody(*B); } Reset(); });
			Do(1.5f, [=, this]() { CaptureMove = FVector2D(0.0f, 1.0f); });
			Do(1.2f, [=]() { Orbit(90.0f, 380.0f, 40.0f); });
			Snap(0.0f, FString::Printf(TEXT("c_%s_1_jog_side"), Body));
			Do(0.35f, [=]() { Orbit(90.0f, 380.0f, 40.0f); });
			Snap(0.0f, FString::Printf(TEXT("c_%s_2_jog_side"), Body));
			Do(0.1f, [=]() { Orbit(200.0f, 360.0f, 60.0f); });
			Snap(0.0f, FString::Printf(TEXT("c_%s_3_jog_behind"), Body));
			Act([=]() { if (ASOCharacter* H = Hero()) { H->HandleSprintPressed(); } });
			Do(1.0f, [=]() { Orbit(90.0f, 420.0f, 40.0f); });
			Snap(0.0f, FString::Printf(TEXT("c_%s_4_sprint_side"), Body));
			Do(0.15f, [=]() { Orbit(90.0f, 420.0f, 40.0f); });
			Snap(0.0f, FString::Printf(TEXT("c_%s_5_sprint_side"), Body));
			Act([=]() { if (ASOCharacter* H = Hero()) { H->HandleCrouchPressed(); } });
			Do(0.25f, [=]() { Orbit(90.0f, 380.0f, 30.0f); });
			Snap(0.0f, FString::Printf(TEXT("c_%s_6_slide"), Body));
			Act([=]() { if (ASOCharacter* H = Hero()) { H->HandleCrouchReleased(); H->HandleJumpPressed(); } });
			Do(0.3f, [=]() { Orbit(90.0f, 380.0f, 40.0f); });
			Snap(0.0f, FString::Printf(TEXT("c_%s_7_jump"), Body));
			Act([=]() { if (ASOCharacter* H = Hero()) { H->HandleJumpReleased(); } });
			Do(0.8f, [=]() { Reset(); });
			Do(0.8f, [=]() { EmptyReload(); });
			Do(1.1f, [=]() { Orbit(60.0f, 260.0f, 30.0f); });        // (timed: about mid-swap on the rifle)
			Snap(0.0f, FString::Printf(TEXT("c_%s_8_reload"), Body));
			Do(2.5f, [=]() { if (ASOCharacter* H = Hero()) { H->HandleWeapon2(); } });
			Do(0.35f, [=]() { Orbit(40.0f, 260.0f, 30.0f); });
			Snap(0.0f, FString::Printf(TEXT("c_%s_9_swap"), Body));
			Do(1.0f, [=, this]()
			{
				if (ASOCharacter* H = Hero())
				{
					H->HandleWeapon1();
					if (USOLocomotionAnimInstance* A = Cast<USOLocomotionAnimInstance>(H->GetMesh()->GetAnimInstance()))
					{
						A->FidgetDelay = FVector2D(0.5f, 0.5f);
						A->ResetFidgetTimer();
					}
				}
			});
			Do(2.2f, [=]() { Orbit(30.0f, 260.0f, 30.0f); });
			Snap(0.0f, FString::Printf(TEXT("c_%s_10_idle_variation"), Body));
			// the sealed helmet, worn through the inventory, then off again (the hair comes back)
			auto Helmet = [=, this](bool bOn)
			{
				if (USOInventoryComponent* Inv = SOFindInventory(this))
				{
					const FSOArmorInstance* H = Inv->GetArmor().FindByPredicate([](const FSOArmorInstance& A) { return A.Slot == TEXT("head") && A.Item == TEXT("orion_helmet"); });
					if (H && H->bEquipped != bOn)
					{
						Inv->EquipArmor(H->Uid);
					}
				}
			};
			Act([=]() { Helmet(true); Orbit(10.0f, 150.0f, 55.0f); });
			Snap(1.0f, FString::Printf(TEXT("c_%s_11_helmet_front"), Body));
			Act([=]() { Orbit(45.0f, 150.0f, 55.0f); });
			Snap(0.4f, FString::Printf(TEXT("c_%s_12_helmet_q34"), Body));
			Act([=]() { Orbit(170.0f, 160.0f, 55.0f); });
			Snap(0.4f, FString::Printf(TEXT("c_%s_13_helmet_back"), Body));
			Act([=]() { Helmet(false); Orbit(30.0f, 150.0f, 55.0f); });
			Snap(0.8f, FString::Printf(TEXT("c_%s_14_helmet_off"), Body));
		}
		Do(0.5f, []() {});
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 7)
	{
		// Shoulders while aiming (files b*): pistol and rifle aimed, close orbits round the upper body.
		auto Equip = [Hero](const TCHAR* Arch)
		{
			if (ASOCharacter* H = Hero())
			{
				FRandomStream Rng(FCrc::StrCrc32(Arch));
				H->EquipInstance(USOLootLibrary::MakeWeapon(Arch, 2, 20, Rng));
			}
		};
		auto Own = [this, Hero]() { if (ASOCharacter* H = Hero()) { SetViewTarget(H); } };
		Do(4.0f, [=]() { Look(0.0f); View(ESOViewMode::ThirdPerson); Equip(TEXT("sidearm")); });
		for (const TCHAR* Arch : { TEXT("sidearm"), TEXT("rifle") })
		{
			const FString A = Arch;
			Act([=]() { Own(); Equip(*A); });
			Do(1.2f, [=]() { Aim(true); });
			Snap(0.8f, FString::Printf(TEXT("b_%s_0_camera"), Arch));
			const float Yaws[] = { 180.0f, 225.0f, 270.0f, 315.0f, 20.0f, 90.0f };
			for (int32 i = 0; i < 6; ++i)
			{
				const float Yaw = Yaws[i];
				Act([=]() { Orbit(Yaw, 115.0f, 25.0f); });
				Snap(0.3f, FString::Printf(TEXT("b_%s_%d_yaw%d"), Arch, i + 1, (int32)Yaw));
			}
			Act([=]() { Aim(false); });
			Snap(0.6f, FString::Printf(TEXT("b_%s_7_hip_behind_left"), Arch));
		}
		Do(0.5f, []() {});
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 6)
	{
		// Aiming (files a1..a17): the third-person holds (rifle, pistol, sniper) from the shoulder camera, the side
		// and the front, hip and aimed; the scope view in both views; the crosshair rules.
		auto Equip = [Hero](const TCHAR* Arch, const TCHAR* Sight)
		{
			if (ASOCharacter* H = Hero())
			{
				FRandomStream Rng(FCrc::StrCrc32(Arch));
				FSOWeaponInstance W = USOLootLibrary::MakeWeapon(Arch, 2, 20, Rng);
				W.Sight = Sight;
				H->EquipInstance(W);
			}
		};
		auto Own = [this, Hero]() { if (ASOCharacter* H = Hero()) { SetViewTarget(H); } };
		Do(4.0f, [=]() { Look(0.0f); View(ESOViewMode::ThirdPerson); Equip(TEXT("rifle"), TEXT("default")); });
		Snap(1.2f, TEXT("a1_tp_rifle_hip"));
		Act([=]() { Aim(true); });
		Snap(0.8f, TEXT("a2_tp_rifle_ads"));
		Act([=]() { Orbit(90.0f, 170.0f, 15.0f); });
		Snap(0.4f, TEXT("a3_tp_rifle_ads_side"));
		Act([=]() { Orbit(35.0f, 190.0f, 25.0f); });
		Snap(0.4f, TEXT("a4_tp_rifle_ads_front"));
		Act([=]() { Aim(false); });
		Snap(0.8f, TEXT("a5_tp_rifle_hip_front"));
		Act([=]() { Orbit(90.0f, 170.0f, 15.0f); });
		Snap(0.4f, TEXT("a6_tp_rifle_hip_side"));
		Act([=]() { Own(); Look(-35.0f); });
		Snap(0.8f, TEXT("a7_tp_rifle_look_down"));
		Act([=]() { Look(30.0f); });
		Snap(0.8f, TEXT("a8_tp_rifle_look_up"));
		Act([=]() { Look(0.0f); Equip(TEXT("pistol"), TEXT("default")); });
		Snap(1.2f, TEXT("a9_tp_pistol_hip"));
		Act([=]() { Aim(true); });
		Snap(0.8f, TEXT("a10_tp_pistol_ads"));
		Act([=]() { Orbit(90.0f, 170.0f, 15.0f); });
		Snap(0.4f, TEXT("a11_tp_pistol_ads_side"));
		Act([=]() { Aim(false); Own(); Equip(TEXT("bolt"), TEXT("x8")); });
		Snap(1.2f, TEXT("a12_tp_sniper_hip"));
		Act([=]() { Aim(true); });
		Snap(0.15f, TEXT("a13_tp_sniper_shouldering"));
		Snap(0.8f, TEXT("a14_tp_sniper_scope"));
		Act([=]() { Aim(false); View(ESOViewMode::FirstPerson); });
		Snap(0.8f, TEXT("a15_fp_sniper_hip"));
		Act([=]() { Aim(true); });
		Snap(0.9f, TEXT("a16_fp_sniper_scope"));
		Act([=]() { Aim(false); });
		Snap(0.6f, TEXT("a17_fp_unscoped_crosshair_back"));
		Do(0.5f, []() {});
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 2)
	{
		// Loadout screen and both bodies only (files l3..l6, p1..p5).
		auto Hud = [this]() { return Cast<ASOHUD>(GetHUD()); };
		auto OpenSlot = [Hud](const TCHAR* SlotKey) { if (ASOHUD* H = Hud(); H && H->GetInventoryWidget()) { H->GetInventoryWidget()->OpenSlot(SlotKey); } };
		TSharedRef<FTransform> Start = MakeShared<FTransform>();
		Do(4.0f, [=, this]() { Look(0.0f); View(ESOViewMode::FirstPerson); if (ASOCharacter* H = Hero()) { *Start = H->GetActorTransform(); } });
		// first person at the pitch limits, firing, and sprinting (the gun stays in view)
		Act([=]() { Look(-88.0f); });
		Snap(0.8f, TEXT("f1_fp_look_down"));
		Act([=]() { Look(88.0f); });
		Snap(0.8f, TEXT("f2_fp_look_up"));
		Act([=]() { Look(0.0f); Fire(true); });
		Snap(0.08f, TEXT("f3_fp_fire"));
		Act([=]() { Fire(false); if (ASOCharacter* H = Hero()) { H->HandleSprintPressed(); } });
		Act([this]() { CaptureMove = FVector2D(0.0f, 1.0f); });
		Snap(1.6f, TEXT("f4_fp_sprint"));
		Act([this]() { CaptureMove = FVector2D::ZeroVector; });
		Act([=]() { if (ASOCharacter* H = Hero()) { H->TeleportTo(Start->GetLocation(), Start->Rotator()); H->GetCharacterMovement()->StopMovementImmediately(); } });
		Act([=]() { if (ASOCharacter* H = Hero()) { H->HandleSprintReleased(); } });
		// aiming through optics: the window frames the view, irons folded away, no crosshair
		auto EquipSight = [Hero](const TCHAR* Arch, const TCHAR* Sight)
		{
			if (ASOCharacter* H = Hero())
			{
				FRandomStream Rng(FCrc::StrCrc32(Arch));
				FSOWeaponInstance W = USOLootLibrary::MakeWeapon(Arch, 2, 20, Rng);
				W.Sight = Sight;
				H->EquipInstance(W);
			}
		};
		Act([=]() { EquipSight(TEXT("rifle"), TEXT("default")); });
		Do(1.0f, [=]() { Aim(true); });
		Snap(0.8f, TEXT("s0_ads_irons"));
		Act([=]() { Aim(false); EquipSight(TEXT("rifle"), TEXT("reflex")); });
		Snap(1.0f, TEXT("s1_hip_reflex"));
		Act([=]() { Aim(true); });
		Snap(0.8f, TEXT("s2_ads_reflex"));
		Act([=]() { Aim(false); EquipSight(TEXT("carbine"), TEXT("holo")); });
		Do(1.0f, [=]() { Aim(true); });
		Snap(0.8f, TEXT("s3_ads_holo"));
		Act([=]() { Aim(false); EquipSight(TEXT("rifle"), TEXT("default")); });
		// reloading in first person: the gun comes up and cants so the mag well is in view
		Do(1.0f, [=]() { EmptyReload(); });
		Snap(0.0f, TEXT("r1_fp_reload_mag"), MidMag);
		Snap(0.0f, TEXT("r2_fp_reload_rack"), MidRack);
		Snap(4.0f, TEXT("m1_minimap"));                       // the map picture is captured ~1-3.5 s after load
		Act([=]() { if (ASOHUD* H = Hud()) { H->ToggleMap(); } });
		Snap(1.0f, TEXT("m2_map_screen"));
		Act([=]() { if (ASOHUD* H = Hud()) { H->ToggleMap(); } });
		Act([=]() { if (ASOHUD* H = Hud()) { H->ToggleInventory(); } });
		Snap(1.5f, TEXT("l3_inventory"));
		Act([=]() { OpenSlot(TEXT("0")); });
		Snap(0.6f, TEXT("l4_inventory_primary"));
		Act([=]() { OpenSlot(TEXT("outer")); });
		Snap(0.6f, TEXT("l5_inventory_coat"));
		Act([=]() { OpenSlot(TEXT("hands")); });
		Snap(0.6f, TEXT("l5b_inventory_hands"));
		Act([=, this]() { OpenSlot(TEXT("")); if (USOInventoryComponent* Inv = SOFindInventory(this)) { Inv->SetBody(TEXT("female")); } });
		Snap(1.5f, TEXT("l6_inventory_female"));
		Act([=, this]() { if (ASOHUD* H = Hud()) { H->ToggleInventory(); } View(ESOViewMode::ThirdPerson); Orbit(10.0f, 260.0f, 30.0f); });
		Snap(1.0f, TEXT("p1_female_front"));
		Act([=, this]() { Orbit(40.0f, 90.0f, 75.0f); });
		Snap(0.5f, TEXT("p2_female_face"));
		Act([=, this]() { if (USOInventoryComponent* Inv = SOFindInventory(this)) { Inv->SetBody(TEXT("male")); } Orbit(10.0f, 260.0f, 30.0f); });
		Snap(1.2f, TEXT("p3_male_front"));
		Act([=, this]() { Orbit(160.0f, 260.0f, 30.0f); });
		Snap(0.5f, TEXT("p4_male_back"));
		Act([=, this]() { Orbit(40.0f, 90.0f, 75.0f); });
		Snap(0.5f, TEXT("p5_male_face"));
		// third person on the move: legs turn toward a strafe, the cycle runs backward for a backpedal
		Act([=, this]() { View(ESOViewMode::ThirdPerson); CaptureMove = FVector2D(1.0f, 0.0f); });
		Do(0.9f, [=, this]() { Orbit(35.0f, 320.0f, 60.0f); });
		Snap(0.0f, TEXT("t1_tp_strafe_right"));
		Act([=, this]() { CaptureMove = FVector2D(0.0f, -1.0f); });
		Do(0.9f, [=, this]() { Orbit(70.0f, 320.0f, 60.0f); });
		Snap(0.0f, TEXT("t2_tp_backpedal"));
		Act([=, this]() { CaptureMove = FVector2D(-0.7f, 0.7f); });
		Do(0.9f, [=, this]() { Orbit(20.0f, 320.0f, 60.0f); });
		Snap(0.0f, TEXT("t3_tp_forward_left"));
		Act([=, this]() { CaptureMove = FVector2D::ZeroVector; if (ASOCharacter* H = Hero()) { H->TeleportTo(Start->GetLocation(), Start->Rotator()); } });
		// dying: the gun leaves the hands and falls with the body
		Act([=, this]() { if (ASOCharacter* H = Hero()) { USOCombatStatics::ApplyDamage(nullptr, H, 100000.0f, false); } Orbit(70.0f, 320.0f, 120.0f); });
		Snap(2.5f, TEXT("d1_death_gun_dropped"));
		Do(0.5f, []() {});
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	if (Set == 1)
	{
		// Hold study: every gun in the hands from every side the player sees it.
		const TCHAR* Guns[] = { TEXT("rifle"), TEXT("carbine"), TEXT("dmr"), TEXT("ksmg"), TEXT("bolt"), TEXT("pistol"), TEXT("revolver"), TEXT("pump"),
			TEXT("auto"), TEXT("pulse"), TEXT("scout"), TEXT("handcannon"), TEXT("shotgun"), TEXT("sniper"), TEXT("smg"), TEXT("sidearm"), TEXT("energy"),
			TEXT("hmg"), TEXT("rocket"), TEXT("spitter"), TEXT("bile"), TEXT("brood"), TEXT("vr_rifle"), TEXT("vr_sniper"), TEXT("vr_smg"), TEXT("vr_shotgun"),
			TEXT("vr_lmg"), TEXT("vr_handcannon"), TEXT("vr_pistol"), TEXT("vr_fusion"), TEXT("vr_rocket") };
		auto Arm = [Hero](const TCHAR* Arch)
		{
			if (ASOCharacter* H = Hero())
			{
				FRandomStream Rng(FCrc::StrCrc32(Arch));
				FSOWeaponInstance W = USOLootLibrary::MakeWeapon(Arch, 2, 20, Rng);
				W.Sight = TEXT("default");
				H->EquipInstance(W);
			}
		};
		auto Reloading = [Weapon](float F) { return [Weapon, F]() { const ASOWeapon* W = Weapon(); return W && W->IsReloading() && W->GetReloadProgress() > F; }; };
		FString Only;
		FParse::Value(FCommandLine::Get(), TEXT("SOGuns="), Only, false); // a comma list
		Do(4.0f, [=, this]() { Look(0.0f); });
		for (int32 i = 0; i < UE_ARRAY_COUNT(Guns); ++i)
		{
			const TCHAR* Arch = Guns[i];
			if (!Only.IsEmpty() && !Only.Contains(Arch))
			{
				continue;
			}
			const FString Tag = FString::Printf(TEXT("h%02d_%s"), i, Arch);
			Act([=, this]() { SetViewTarget(GetPawn()); View(ESOViewMode::FirstPerson); Look(0.0f); Arm(Arch); });
			Snap(1.0f, Tag + TEXT("_a_hip"));
			Act([=, this]() { Aim(true); });
			Snap(0.8f, Tag + TEXT("_b_ads"));
			Act([=, this]() { Aim(false); });
			Do(0.5f, [=]() { EmptyReload(); });
			Snap(0.0f, Tag + TEXT("_c_reload"), Reloading(0.4f));
			Snap(0.0f, Tag + TEXT("_c2_reload"), Reloading(0.62f));
			Snap(0.0f, Tag + TEXT("_c3_reload"), Reloading(0.8f));
			Do(5.0f, []() {});
			Act([=, this]() { View(ESOViewMode::ThirdPerson); Orbit(80.0f, 150.0f, 15.0f); });
			Snap(0.8f, Tag + TEXT("_d_tp_right"));
			Act([=, this]() { Orbit(-55.0f, 150.0f, 25.0f); });
			Snap(0.4f, Tag + TEXT("_e_tp_left"));
			Act([=, this]() { Aim(true); Orbit(100.0f, 140.0f, 5.0f); });
			Snap(0.8f, Tag + TEXT("_f_tp_ads"));
			Act([=, this]() { Aim(false); });
		}
		GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
		return;
	}
	Do(4.0f, [=, this]() { Look(0.0f); }); // shaders and streaming settle first
	Snap(1.0f, TEXT("1_hip"));
	Act([=, this]() { Fire(true); });
	Snap(0.3f, TEXT("2_firing"));
	Act([=, this]() { Fire(false); });
	Snap(0.6f, TEXT("3_impacts"));
	Act([=, this]() { Aim(true); });
	Snap(1.0f, TEXT("4_ads"));
	Act([=, this]() { Fire(true); });
	Snap(0.25f, TEXT("4b_ads_firing"));
	Act([=, this]() { Fire(false); });
	Snap(1.2f, TEXT("4c_ads_impacts"));
	Act([=, this]() { Aim(false); EmptyReload(); });
	Snap(0.0f, TEXT("5_reload_mag"), MidMag);
	Snap(0.0f, TEXT("5b_rack"), MidRack);
	Act([=, this]() { Look(-60.0f); });
	Snap(2.0f, TEXT("5c_look_down"));
	Act([=, this]() { Look(0.0f); View(ESOViewMode::ThirdPerson); });
	Snap(1.0f, TEXT("6_third_person"));
	Act([=, this]() { Fire(true); });
	Snap(0.6f, TEXT("7_third_person_firing"));
	Act([=, this]() { Fire(false); });
	Snap(0.5f, TEXT("7a_third_person_impacts"));
	Act([=, this]() { Aim(true); });
	Snap(0.8f, TEXT("7b_third_person_ads"));
	Act([=, this]() { Orbit(90.0f, 190.0f, 20.0f); });
	Snap(0.4f, TEXT("8_right_side_ads"));
	Act([=, this]() { Aim(false); });
	Snap(0.8f, TEXT("8b_right_side_hip"));
	Act([=, this]() { Orbit(-90.0f, 190.0f, 20.0f); });
	Snap(0.4f, TEXT("8c_left_side_hip"));
	Act([=, this]() { Orbit(30.0f, 210.0f, 30.0f); });
	Snap(0.4f, TEXT("9_front_hip"));
	Act([=, this]() { Aim(true); });
	Snap(0.8f, TEXT("9a_front_ads"));
	Act([=, this]() { Aim(false); Orbit(90.0f, 190.0f, 20.0f); Look(-45.0f); });
	Snap(0.8f, TEXT("9b_side_look_down"));
	Act([=, this]() { Look(35.0f); });
	Snap(0.8f, TEXT("9c_side_look_up"));
	Act([=, this]() { Look(0.0f); Orbit(-70.0f, 170.0f, 30.0f); EmptyReload(); });
	Snap(0.0f, TEXT("9d_left_side_mag"), MidMag);
	Snap(0.0f, TEXT("9e_left_side_rack"), MidRack);
	Act([=, this]() { SetViewTarget(GetPawn()); View(ESOViewMode::FirstPerson); Look(0.0f); });

	// Stage 5: every archetype in hand (rarity glow, mounted optics), the reload families mid-way, the projectile kinds
	// firing, an optic picture, loot cores by rarity, the reliquary and the inventory screen.
	auto Equip = [Hero](const TCHAR* Arch, int32 Rarity, const TCHAR* Sight)
	{
		ASOCharacter* H = Hero();
		if (!H)
		{
			return;
		}
		FRandomStream Rng(FCrc::StrCrc32(Arch));
		FSOWeaponInstance W = USOLootLibrary::MakeWeapon(Arch, Rarity, 20, Rng);
		if (Sight)
		{
			W.Sight = Sight;
		}
		H->EquipInstance(W);
	};
	auto MidReload = [Weapon](float F) { return [Weapon, F]() { const ASOWeapon* W = Weapon(); return W && W->IsReloading() && W->GetReloadProgress() > F; }; };
	const TCHAR* All[] = { TEXT("rifle"), TEXT("carbine"), TEXT("dmr"), TEXT("ksmg"), TEXT("bolt"), TEXT("pistol"), TEXT("revolver"), TEXT("pump"),
		TEXT("auto"), TEXT("pulse"), TEXT("scout"), TEXT("handcannon"), TEXT("shotgun"), TEXT("sniper"), TEXT("smg"), TEXT("sidearm"), TEXT("energy"),
		TEXT("hmg"), TEXT("rocket"), TEXT("spitter"), TEXT("bile"), TEXT("brood") };
	for (int32 i = 0; i < UE_ARRAY_COUNT(All); ++i)
	{
		const TCHAR* Arch = All[i];
		Act([=, this]() { Equip(Arch, i % 5, nullptr); });
		Snap(0.9f, *FString::Printf(TEXT("g%02d_%s"), i, Arch));
	}
	// reload families mid-way (empty: chambering too)
	const TPair<const TCHAR*, float> Reloads[] = { { TEXT("pistol"), 0.82f }, { TEXT("carbine"), 0.84f }, { TEXT("revolver"), 0.32f }, { TEXT("revolver"), 0.72f },
		{ TEXT("pump"), 0.3f }, { TEXT("bolt"), 0.35f }, { TEXT("spitter"), 0.6f }, { TEXT("auto"), 0.5f } };
	for (int32 i = 0; i < UE_ARRAY_COUNT(Reloads); ++i)
	{
		const TCHAR* Arch = Reloads[i].Key;
		Act([=, this]() { Equip(Arch, 2, nullptr); });
		Do(0.5f, [=]() { EmptyReload(); });
		Snap(0.0f, *FString::Printf(TEXT("r%d_%s"), i, Arch), MidReload(Reloads[i].Value));
		Do(4.0f, []() {});
	}
	// projectile kinds firing (screenshot a moment after the shot)
	const TPair<const TCHAR*, float> Shots[] = { { TEXT("pump"), 0.06f }, { TEXT("auto"), 0.08f }, { TEXT("rocket"), 0.25f }, { TEXT("spitter"), 0.2f }, { TEXT("brood"), 0.5f } };
	for (int32 i = 0; i < UE_ARRAY_COUNT(Shots); ++i)
	{
		const TCHAR* Arch = Shots[i].Key;
		Act([=, this]() { Equip(Arch, 3, nullptr); Look(-4.0f); });
		Do(0.8f, [=]() { Fire(true); });
		Do(0.05f, [=]() { Fire(false); });
		Snap(Shots[i].Value, *FString::Printf(TEXT("s%d_%s"), i, Arch));
		Do(1.5f, []() {});
	}
	// optics: a 4x scope on the rifle (the scope picture), a holo on the carbine
	Act([=, this]() { Equip(TEXT("rifle"), 3, TEXT("x4")); Look(0.0f); });
	Act([=, this]() { Aim(true); });
	Snap(0.9f, TEXT("o1_rifle_x4_scope"));
	Act([=, this]() { Aim(false); Equip(TEXT("carbine"), 3, TEXT("holo")); });
	Act([=, this]() { Aim(true); });
	Snap(0.9f, TEXT("o2_carbine_holo"));
	Act([=, this]() { Aim(false); });
	// loot cores of every rarity and the reliquary
	Act([=, this]()
	{
		if (USOLootSubsystem* Loot = GetWorld()->GetSubsystem<USOLootSubsystem>(); Loot && Hero())
		{
			const FVector Base = Hero()->GetActorLocation() + Hero()->GetActorForwardVector() * 700.0f - FVector(0, 0, 90.0f);
			for (int32 r = 0; r < 5; ++r)
			{
				Loot->SpawnPickup(Base + Hero()->GetActorRightVector() * (r - 2) * 160.0f, ESOPickupKind::Core, r, 20);
			}
			Loot->SpawnPickup(Base + Hero()->GetActorForwardVector() * -250.0f, ESOPickupKind::Ammo, 0, 20);
		}
		Look(-8.0f);
	});
	Snap(1.5f, TEXT("l1_loot_cores"));
	Act([=, this]()
	{
		for (TActorIterator<ASOReliquary> It(GetWorld()); It; ++It)
		{
			Orbit(0.0f, 1.0f, 0.0f); // reset the free camera, then frame the reliquary from the player's side
			const FVector At = It->GetActorLocation();
			CaptureCamera->SetActorLocationAndRotation(At + FVector(-260.0f, 180.0f, 160.0f), (At + FVector(0, 0, 70.0f) - (At + FVector(-260.0f, 180.0f, 160.0f))).Rotation());
			if (ASOCharacter* H = Hero())
			{
				It->Interact(H);
			}
			break;
		}
	});
	Snap(0.6f, TEXT("l2_reliquary_opened"));
	Act([=, this]() { SetViewTarget(GetPawn()); if (ASOHUD* Hud = Cast<ASOHUD>(GetHUD())) { Hud->ToggleInventory(); } });
	Snap(1.0f, TEXT("l3_inventory"));
	auto OpenSlot = [this](const TCHAR* SlotKey)
	{
		if (ASOHUD* Hud = Cast<ASOHUD>(GetHUD()); Hud && Hud->GetInventoryWidget())
		{
			Hud->GetInventoryWidget()->OpenSlot(SlotKey);
		}
	};
	Act([=]() { OpenSlot(TEXT("0")); });
	Snap(0.6f, TEXT("l4_inventory_primary"));
	Act([=]() { OpenSlot(TEXT("outer")); });
	Snap(0.6f, TEXT("l5_inventory_coat"));
	Act([=, this]() { OpenSlot(TEXT("")); if (USOInventoryComponent* Inv = SOFindInventory(this)) { Inv->SetBody(TEXT("female")); } });
	Snap(1.2f, TEXT("l6_inventory_female"));
	Act([=, this]() { if (ASOHUD* Hud = Cast<ASOHUD>(GetHUD())) { Hud->ToggleInventory(); } View(ESOViewMode::ThirdPerson); Orbit(10.0f, 260.0f, 30.0f); });
	Snap(1.0f, TEXT("p1_female_front"));
	Act([=, this]() { Orbit(160.0f, 260.0f, 30.0f); });
	Snap(0.5f, TEXT("p2_female_back"));
	Act([=, this]() { if (USOInventoryComponent* Inv = SOFindInventory(this)) { Inv->SetBody(TEXT("male")); } Orbit(10.0f, 260.0f, 30.0f); });
	Snap(1.2f, TEXT("p3_male_front"));
	Act([=, this]() { Orbit(160.0f, 260.0f, 30.0f); });
	Snap(0.5f, TEXT("p4_male_back"));
	Act([=, this]() { Orbit(20.0f, 70.0f, 70.0f); });
	Snap(0.5f, TEXT("p5_male_face"));
	Act([=, this]() { SetViewTarget(GetPawn()); View(ESOViewMode::FirstPerson); });
	Do(1.0f, []() {});

	// Poll often so condition cues (mid-reload) land on the right frame.
	GetWorldTimerManager().SetTimer(CaptureTimer, this, &ASOPlayerController::CaptureStep, 0.02f, true);
}

void ASOPlayerController::CaptureStep()
{
	if (USOAreaSubsystem::IsArriving(this))
	{
		return;                                 // (the travelling screen is still up)
	}
	// One cue a frame at most: the timer catches up by firing several times in a slow frame, and an Act 0.05 s after
	// a Snap moved the camera before the screenshot (taken at the end of the frame) was drawn: every picture showed
	// the step after its own.
	static uint64 LastFrame = 0;
	if (GFrameCounter == LastFrame)
	{
		return;
	}
	LastFrame = GFrameCounter;
	CaptureWait += FMath::Max(0.02f, GetWorld()->GetDeltaSeconds());
	if (!CaptureCues.IsValidIndex(CaptureIndex))
	{
		GetWorldTimerManager().ClearTimer(CaptureTimer);
		if (bCaptureQuit)
		{
			UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
		}
		return;
	}
	const FCaptureCue& Cue = CaptureCues[CaptureIndex];
	// (a cue whose moment never comes is taken anyway after a while: the series never hangs)
	if (CaptureWait < Cue.Delay || (Cue.Ready && !Cue.Ready() && CaptureWait < Cue.Delay + 8.0f))
	{
		return;
	}
	CaptureWait = 0.0f;
	++CaptureIndex;
	Cue.Action();
}

void ASOPlayerController::SOFxStats(int32 bReset)
{
	USOFxSubsystem* Fx = GetWorld() ? GetWorld()->GetSubsystem<USOFxSubsystem>() : nullptr;
	const USOWeatherSubsystem* Weather = GetWorld() ? GetWorld()->GetSubsystem<USOWeatherSubsystem>() : nullptr;
	if (!Fx)
	{
		return;
	}
	// (the graphics card's own time for the frame: lit clouds laid over one another are what an effect costs there)
	const FString Line = FString::Printf(TEXT("FXCOST particles %d (peak %d of %d), tick %.2f ms (peak %.2f), gave way %d, frame %.1f ms, GPU %.1f ms | rain splashes %d, sheets %d"),
		Fx->GetNumParticles(), Fx->GetPeakParticles(), USOFxSubsystem::MaxParticles, Fx->GetLastTickMs(), Fx->GetPeakTickMs(), Fx->GetDropped(),
		FApp::GetDeltaTime() * 1000.0, FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0)), Weather ? Weather->GetNumSplashes() : 0, Weather ? Weather->GetNumCurtains() : 0);
	UE_LOG(LogShatteredOrbit, Display, TEXT("%s"), *Line);
	ClientMessage(Line);
	if (bReset)
	{
		Fx->ResetStats();
	}
}

void ASOPlayerController::SOFxDensity(float Density)
{
	USOFxSubsystem::Density = FMath::Clamp(Density, 0.0f, 2.0f);
	ClientMessage(FString::Printf(TEXT("effect layers: %.2f"), USOFxSubsystem::Density));
}

void ASOPlayerController::SOFace(const FString& Key, float Value)
{
	ASOCharacter* Hero = Cast<ASOCharacter>(GetPawn());
	USOInventoryComponent* Inventory = Hero ? Hero->GetInventory() : nullptr;
	if (!Inventory)
	{
		return;
	}
	if (Key == TEXT("all"))
	{
		for (const FName K : Hero->GetOutfit().FaceKeys)
		{
			Inventory->ServerSetFace(K, Value);
		}
		return;
	}
	Inventory->ServerSetFace(FName(*Key), Value);
}

void ASOPlayerController::SOBenchmark(float Seconds, int32 bQuitWhenDone)
{
	BenchWarmup = 5.0f;
	BenchLeft = FMath::Max(Seconds, 1.0f);
	bBenchQuit = bQuitWhenDone != 0;
	BenchFrame.Reset();
	BenchGame.Reset();
	BenchRender.Reset();
	BenchGpu.Reset();
	UE_LOG(LogShatteredOrbit, Log, TEXT("Benchmark: 5 s warm-up, then %.0f s"), BenchLeft);
}

void ASOPlayerController::DevPreTick(float DeltaTime)
{
	if (CaptureTurn != 0.0f)
	{
		SetControlRotation(GetControlRotation() + FRotator(0.0f, CaptureTurn * DeltaTime, 0.0f));
	}
}

void ASOPlayerController::DevTick(float DeltaTime)
{
	if (!CaptureMove.IsZero())
	{
		if (APawn* P = GetPawn())
		{
			P->AddMovementInput(P->GetActorForwardVector(), CaptureMove.Y);
			P->AddMovementInput(P->GetActorRightVector(), CaptureMove.X);
		}
	}
	if (BenchWarmup < 0.0f && BenchLeft <= 0.0f)
	{
		return;
	}
	if (BenchWarmup > 0.0f)
	{
		BenchWarmup -= DeltaTime;
		return;
	}
	BenchFrame.Add(DeltaTime * 1000.0f);
	BenchGame.Add(FPlatformTime::ToMilliseconds(GGameThreadTime));
	BenchRender.Add(FPlatformTime::ToMilliseconds(GRenderThreadTime));
	BenchGpu.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0)));
	BenchLeft -= DeltaTime;
	if (BenchLeft <= 0.0f)
	{
		BenchWarmup = -1.0f;
		FinishBenchmark();
	}
}

void ASOPlayerController::FinishBenchmark()
{
	auto Stats = [](TArray<float> V, float& Avg, float& P95)
	{
		Avg = P95 = 0.0f;
		if (V.Num() == 0)
		{
			return;
		}
		V.Sort();
		for (float X : V) { Avg += X; }
		Avg /= V.Num();
		P95 = V[FMath::Min(V.Num() - 1, FMath::FloorToInt(V.Num() * 0.95f))];
	};
	float FA, FP, GA, GP, RA, RP, UA, UP;
	Stats(BenchFrame, FA, FP);
	Stats(BenchGame, GA, GP);
	Stats(BenchRender, RA, RP);
	Stats(BenchGpu, UA, UP);
	FVector2D Size(0, 0);
	if (GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->GetViewportSize(Size);
	}
	UE_LOG(LogShatteredOrbit, Log, TEXT("Benchmark %dx%d, %d frames: frame %.2f ms avg (%.0f fps), %.2f ms p95 | game %.2f / %.2f | render %.2f / %.2f | GPU %.2f / %.2f (avg / p95 ms)"),
		(int32)Size.X, (int32)Size.Y, BenchFrame.Num(), FA, FA > 0.0f ? 1000.0f / FA : 0.0f, FP, GA, GP, RA, RP, UA, UP);
	if (bBenchQuit)
	{
		UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
	}
}

#endif // UE_BUILD_SHIPPING
