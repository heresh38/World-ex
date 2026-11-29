#include "SOPlayerController.h"
#include "SOCombatTypes.h"
#include "SOFxSubsystem.h"
#include "SOWeather.h"
#include "SOEnemy.h"
#include "SOSpecies.h"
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
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "Components/CapsuleComponent.h"
#include "SOOperation.h"
#include "SOOperationBarrier.h"
#include "SOEnemyAIController.h"
#include "SOLog.h"
#include "SOWeapon.h"
#include "SOInventoryComponent.h"
#include "SOLootActors.h"
#include "SOLootLibrary.h"
#include "SOFxSubsystem.h"
#include "SOWeaponData.h"
#include "SOHUD.h"
#include "SOTimeOfDaySubsystem.h"
#include "SOWeather.h"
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

ASOPlayerController::ASOPlayerController()
{
	DefaultMappingContext = TSoftObjectPtr<UInputMappingContext>(FSoftObjectPath(TEXT("/Game/Input/IMC_Default.IMC_Default")));
}

void ASOPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (IsLocalController())
	{
		AddDefaultMappingContext();
		SetInputMode(FInputModeGameOnly());
		SetShowMouseCursor(false);
		// Leaving the window (the Windows key, alt-tab) and coming back: no key stays held, and the game takes the
		// mouse again by itself instead of waiting for a click.
		if (FSlateApplication::IsInitialized())
		{
			ActivationHandle = FSlateApplication::Get().OnApplicationActivationStateChanged().AddUObject(this, &ASOPlayerController::OnWindowActivation);
		}
		// a blast near the eye goes through the plants (the weather owns their sway and knows nothing of the effects)
		if (USOFxSubsystem* Fx = GetWorld() ? GetWorld()->GetSubsystem<USOFxSubsystem>() : nullptr)
		{
			Fx->OnBlast.AddWeakLambda(this, [this](const FVector& Point, float Radius)
			{
				USOWeatherSubsystem* Weather = GetWorld() ? GetWorld()->GetSubsystem<USOWeatherSubsystem>() : nullptr;
				if (Weather && PlayerCameraManager)
				{
					const float Reach = Radius * 8.0f + 600.0f;
					Weather->Shock(1.0f - static_cast<float>(FVector::Dist(PlayerCameraManager->GetCameraLocation(), Point)) / Reach);
				}
			});
		}
		DevBegin(); // (developer tools: nothing in a shipping build)
	}
}

void ASOPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ActivationHandle.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().OnApplicationActivationStateChanged().Remove(ActivationHandle);
	}
	Super::EndPlay(EndPlayReason);
}

void ASOPlayerController::OnWindowActivation(bool bActive)
{
	FlushPressedKeys();
	if (bActive && !bShowMouseCursor)
	{
		SetInputMode(FInputModeGameOnly());
		FSlateApplication::Get().SetAllUserFocusToGameViewport();
	}
}

bool ASOPlayerController::AddDefaultMappingContext()
{
	UInputMappingContext* Context = DefaultMappingContext.LoadSynchronous();
	if (!Context)
	{
		UE_LOG(LogShatteredOrbit, Warning, TEXT("SOPlayerController: %s is missing; run Content/Python/setup_input.py"), *DefaultMappingContext.ToString());
		return false;
	}
	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	if (!Subsystem)
	{
		return false;
	}
	Subsystem->AddMappingContext(Context, DefaultMappingPriority);
	return true;
}

void ASOPlayerController::PlayerTick(float DeltaTime)
{
	DevPreTick(DeltaTime); // (a capture's turn of the view, where a mouse's goes in: nothing in a shipping build)
	Super::PlayerTick(DeltaTime);
	DevTick(DeltaTime); // the developer tools' share of the tick (nothing in a shipping build)
	// The effects take the WEATHER's wind and its air (the owner's VFX rules, 2026-11-28: "wind affects smoke, dust, fog,
	// and debris", "atmospheric particles visible in large environments"): smoke leans the way the trees do, and in a
	// dry wind there is dust in the air round the eye. (The weather knows nothing of the effects: it is told here.)
	if (IsLocalController() && GetWorld())
	{
		USOFxSubsystem* Fx = GetWorld()->GetSubsystem<USOFxSubsystem>();
		const USOWeatherSubsystem* Weather = GetWorld()->GetSubsystem<USOWeatherSubsystem>();
		if (Fx && Weather)
		{
			// (a fifth of the wind's own speed: smoke that leaned at the wind's full pace was gone sideways before it was seen)
			Fx->SetWind(Weather->GetWind() * 0.22f);
			const ESOWeather Now = Weather->GetWeather();
			Fx->SetAir(Now == ESOWeather::Windy ? 1.0f : (Weather->GetRain() > 0.05f ? 0.0f : 0.45f));
		}
	}
}
