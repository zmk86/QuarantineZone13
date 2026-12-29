#include "QZObjectiveHUD.h"

#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "UObject/UObjectIterator.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/ShapeComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundBase.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "HAL/FileManager.h"
#include "Engine/SkeletalMesh.h"
#include "Components/StaticMeshComponent.h"
#include "UnrealClient.h"
#include "Components/WidgetComponent.h"
#include "Camera/CameraComponent.h"
#include "Engine/PostProcessVolume.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Camera/PlayerCameraManager.h"
#include "UnrealClient.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/Widget.h"
#include "Components/Image.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "Components/InputComponent.h"
#include "InputCoreTypes.h"
#include "InputKeyEventArgs.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "Containers/Ticker.h"

namespace
{
	const FLinearColor QZRed(0.86f, 0.16f, 0.13f, 1.f);
	const FLinearColor QZCream(0.94f, 0.90f, 0.83f, 1.f);
	const FLinearColor QZTeal(0.42f, 0.90f, 0.86f, 1.f);
	const FLinearColor QZGrey(0.62f, 0.62f, 0.60f, 1.f);
	const FLinearColor QZBlue(0.20f, 0.58f, 0.98f, 1.f);

	float ReadNumberProp(UObject* Obj, const TCHAR* Name, float Default)
	{
		if (!Obj) return Default;
		if (FProperty* P = Obj->GetClass()->FindPropertyByName(FName(Name)))
		{
			if (FFloatProperty* FP = CastField<FFloatProperty>(P)) return FP->GetPropertyValue_InContainer(Obj);
			if (FDoubleProperty* DP = CastField<FDoubleProperty>(P)) return (float)DP->GetPropertyValue_InContainer(Obj);
			if (FIntProperty* IP = CastField<FIntProperty>(P)) return (float)IP->GetPropertyValue_InContainer(Obj);
		}
		return Default;
	}

	// QA "win" probe: set when the injected confirm click should reload the map; survives the ReloadLevel so the
	// fresh HUD instance knows it is back at the main menu on purpose (and not at app start).
	bool GQzQaWinConfirmInjected = false;
}

AQZObjectiveHUD::AQZObjectiveHUD()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
}

void AQZObjectiveHUD::BeginPlay()
{
	Super::BeginPlay();
	bQaMode = FParse::Param(FCommandLine::Get(), TEXT("qzqa"));
	LoadAssets();
	RefreshZombieCount();
	if (AliveZombies > 0) TotalZombies = AliveZombies;
	// A paused world only ticks pause-tickable actors sporadically (especially in PIE),
	// which would make the Canvas menu and the 2.4 s briefing stutter or expire early.
	// The core ticker runs every rendered frame regardless of world pause, so while the
	// menu holds the world paused we pump this HUD's own Tick from there.
	PausePumpHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &AQZObjectiveHUD::PauseUiPump), 0.f);
	if (UWorld* W = GetWorld())
	{
		// See real ESC presses before the controller's input stack does (and strip any Escape -> QuitGame
		// binding in the same call, so the key can never reach the template's QuitGame node).
		if (UGameViewportClient* VC = W->GetGameViewport())
		{
			VC->OnInputKey().AddUObject(this, &AQZObjectiveHUD::HandleViewportKey);
			bEscHookBound = true;
		}
		// Fresh pawns / weapons spawned mid-game (second life respawn) get flagged for a helper-shape rescan.
		ActorSpawnedHandle = W->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateUObject(this, &AQZObjectiveHUD::HandleActorSpawned));
	}
}

void AQZObjectiveHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (bEscHookBound)
	{
		bEscHookBound = false;
		if (UWorld* W = GetWorld())
		{
			if (UGameViewportClient* VC = W->GetGameViewport()) VC->OnInputKey().RemoveAll(this);
		}
	}
	if (ActorSpawnedHandle.IsValid())
	{
		if (UWorld* W = GetWorld()) W->RemoveOnActorSpawnedHandler(ActorSpawnedHandle);
		ActorSpawnedHandle.Reset();
	}
	if (PausePumpHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(PausePumpHandle);
		PausePumpHandle.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

bool AQZObjectiveHUD::PauseUiPump(float DeltaTime)
{
	++PumpCalls;
	if (bMenuWorldPaused && !bPumpReentry)
	{
		if (UWorld* W = GetWorld())
		{
			if (W->IsPaused())
			{
				++PumpTicks;
				TGuardValue<bool> Guard(bPumpReentry, true);
				Tick(DeltaTime);
			}
		}
	}
	return true;
}

void AQZObjectiveHUD::LoadAssets()
{
	TexKeyArt = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/Textures/UI_MenuKeyArt.UI_MenuKeyArt"));
	TexTitleOverlay = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/Textures/UI_TitleOverlay.UI_TitleOverlay"));
	TexDeathOverlay = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/Textures/UI_DeathOverlay.UI_DeathOverlay"));
	TexPauseOverlay = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/Textures/UI_PauseOverlay.UI_PauseOverlay"));
	TexVictoryOverlay = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/Textures/UI_VictoryOverlay.UI_VictoryOverlay"));
	TexTrackerPanel = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/Textures/UI_TrackerPanel.UI_TrackerPanel"));

	FontSerifHeavy = LoadObject<UFont>(nullptr, TEXT("/Game/UI/Fonts/SourceHanSerifCN-Heavy_Font.SourceHanSerifCN-Heavy_Font"));
	FontSerifBold = LoadObject<UFont>(nullptr, TEXT("/Game/UI/Fonts/SourceHanSerifCN-Heavy_Font.SourceHanSerifCN-Heavy_Font"));
	FontSansBold = LoadObject<UFont>(nullptr, TEXT("/Game/UI/Fonts/SourceHanSansCN-Bold_Font.SourceHanSansCN-Bold_Font"));
	FontSansRegular = LoadObject<UFont>(nullptr, TEXT("/Game/UI/Fonts/SourceHanSansCN-Regular_Font.SourceHanSansCN-Regular_Font"));
	FontStaat = LoadObject<UFont>(nullptr, TEXT("/Game/UI/Fonts/Staatliches-Regular_Font.Staatliches-Regular_Font"));

	SndMenuMusic = LoadObject<USoundBase>(nullptr, TEXT("/Game/UI/Audio/Menu/SW_MenuMusic_Loop.SW_MenuMusic_Loop"));
	SndClick = LoadObject<USoundBase>(nullptr, TEXT("/Game/UI/Audio/Menu/SW_UI_Click.SW_UI_Click"));
	SndBack = LoadObject<USoundBase>(nullptr, TEXT("/Game/UI/Audio/Menu/SW_UI_Back.SW_UI_Back"));
	SndHover = LoadObject<USoundBase>(nullptr, TEXT("/Game/UI/Audio/Menu/SW_UI_Hover.SW_UI_Hover"));
	SndEquip = LoadObject<USoundBase>(nullptr, TEXT("/Game/InfimaGames/RealisticAssaultRifle/Audio/SC_RAR_AssaultRifle_Equip.SC_RAR_AssaultRifle_Equip"));
}

void AQZObjectiveHUD::PlayUi(USoundBase* Sound, float Volume)
{
	if (Sound && GetWorld())
	{
		// UI cues must keep playing while the game is paused (menu / briefing).
		if (UAudioComponent* AC = UGameplayStatics::CreateSound2D(GetWorld(), Sound, Volume, 1.f, 0.f, nullptr, false, true))
		{
			AC->bIsUISound = true;
			AC->Play();
		}
	}
}

void AQZObjectiveHUD::StartMenuMusic()
{
	if (!MenuMusicComp && SndMenuMusic && GetWorld())
	{
		MenuMusicComp = UGameplayStatics::CreateSound2D(GetWorld(), SndMenuMusic, 0.45f, 1.f, 0.f, nullptr, false, false);
		if (MenuMusicComp)
		{
			MenuMusicComp->bIsUISound = true;
			MenuMusicComp->Play();
		}
	}
}

void AQZObjectiveHUD::StopMenuMusic()
{
	if (MenuMusicComp)
	{
		MenuMusicComp->FadeOut(0.35f, 0.f);
		MenuMusicComp = nullptr;
	}
}

APawn* AQZObjectiveHUD::GetPlayerPawn() const
{
	if (APlayerController* PC = GetOwningPlayerController()) return PC->GetPawn();
	return nullptr;
}

int32 AQZObjectiveHUD::GetLives() const
{
	if (APlayerController* PC = GetOwningPlayerController())
	{
		return FMath::RoundToInt(ReadNumberProp(PC, TEXT("Lives"), 2.f));
	}
	return 2;
}

float AQZObjectiveHUD::GetHealth() const
{
	APawn* P = GetPlayerPawn();
	if (!P) return 100.f;
	UObject* HealthObj = nullptr;
	FProperty* Prop = P->GetClass()->FindPropertyByName(FName(TEXT("Health")));
	if (Prop)
	{
		if (FObjectPropertyBase* OP = CastField<FObjectPropertyBase>(Prop))
		{
			HealthObj = OP->GetObjectPropertyValue_InContainer(P);
		}
		else
		{
			return ReadNumberProp(P, TEXT("Health"), 100.f);
		}
	}
	if (!HealthObj)
	{
		const TSet<UActorComponent*>& Comps = P->GetComponents();
		for (UActorComponent* C : Comps)
		{
			if (!C) continue;
			if (FProperty* CP = C->GetClass()->FindPropertyByName(FName(TEXT("Health"))))
			{
				if (FObjectPropertyBase* OP = CastField<FObjectPropertyBase>(CP))
				{
					HealthObj = OP->GetObjectPropertyValue_InContainer(C);
					if (HealthObj) break;
				}
			}
			if (C->GetClass()->GetName().Contains(TEXT("Health")))
			{
				HealthObj = C;
				break;
			}
		}
	}
	if (HealthObj)
	{
		// Read the first numeric health-ish property on BPAC_IG_Health (CurrentHealth / Health / HP).
		float Best = -1.f; int32 BestScore = -1;
		for (TFieldIterator<FProperty> It(HealthObj->GetClass()); It; ++It)
		{
			FProperty* Pr = *It;
			const FString N = Pr->GetName();
			if (!N.Contains(TEXT("Health")) && !N.Contains(TEXT("HP"))) continue;
			float V = -1.f;
			if (FFloatProperty* FP = CastField<FFloatProperty>(Pr)) V = FP->GetPropertyValue_InContainer(HealthObj);
			else if (FDoubleProperty* DP = CastField<FDoubleProperty>(Pr)) V = (float)DP->GetPropertyValue_InContainer(HealthObj);
			else if (FIntProperty* IP = CastField<FIntProperty>(Pr)) V = (float)IP->GetPropertyValue_InContainer(HealthObj);
			if (V < 0.f) continue;
			int32 Score = 0;
			if (N.Contains(TEXT("Current"))) Score += 2;
			if (!N.Contains(TEXT("Max"))) Score += 1;
			if (Score > BestScore) { BestScore = Score; Best = V; }
		}
		if (Best >= 0.f) return Best;
	}
	return 100.f;
}

void AQZObjectiveHUD::RefreshZombieCount()
{
	int32 Alive = 0;
	if (UWorld* W = GetWorld())
	{
		for (TActorIterator<APawn> It(W); It; ++It)
		{
			APawn* A = *It;
			if (!A || !IsValid(A)) continue;
			if (!A->GetClass()->GetName().StartsWith(TEXT("Monster_NBC"))) continue;
			float H = ReadNumberProp(A, TEXT("Health"), 100.f);
			if (H > 0.01f) ++Alive;
		}
	}
	AliveZombies = Alive;
	Kills = FMath::Clamp(TotalZombies - AliveZombies, 0, TotalZombies);
}

void AQZObjectiveHUD::SetMouseMode(bool bCursor, bool bGameAndUi)
{
	APlayerController* PC = GetOwningPlayerController();
	if (!PC) return;
	if (bCursor)
	{
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = true;
	}
	else
	{
		FInputModeGameOnly Mode;
		Mode.SetConsumeCaptureMouseDown(false);
		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = false;
	}
}

void AQZObjectiveHUD::DisablePawnInput()
{
	if (APlayerController* PC = GetOwningPlayerController())
	{
		if (APawn* P = PC->GetPawn()) P->DisableInput(PC);
	}
}

void AQZObjectiveHUD::EnablePawnInput()
{
	if (APlayerController* PC = GetOwningPlayerController())
	{
		if (APawn* P = PC->GetPawn()) P->EnableInput(PC);
	}
}

void AQZObjectiveHUD::StripTemplateEscapeQuit(APlayerController* PC)
{
	// The template's PlayerController blueprint (BP_IG_PC_Default) binds the Escape key to
	// QuitGame. That binding lives in input components as a regular key binding, so removing
	// it here leaves ESC free for our own pause / resume flow. Check the controller, its
	// components, the pawn and the pawn's components (a respawned pawn carries its own set).
	if (!PC) return;
	auto StripComp = [](UInputComponent* IC)
	{
		if (!IC) return;
		TArray<FInputKeyBinding>& KBs = IC->KeyBindings;
		for (int32 i = KBs.Num() - 1; i >= 0; --i)
		{
			if (KBs[i].Chord.Key == EKeys::Escape) KBs.RemoveAt(i);
		}
	};
	StripComp(PC->InputComponent);
	TInlineComponentArray<UInputComponent*> PCComps(PC);
	for (UInputComponent* IC : PCComps) StripComp(IC);
	if (APawn* P = PC->GetPawn())
	{
		StripComp(P->InputComponent);
		TInlineComponentArray<UInputComponent*> PComps(P);
		for (UInputComponent* IC : PComps) StripComp(IC);
	}
}

void AQZObjectiveHUD::StripAllEscapeBindings()
{
	// Full sweep over every input component in this world (controller, pawn, level script, ...):
	// no Escape key binding may survive anywhere while our pause flow owns the key.
	UWorld* W = GetWorld();
	if (!W) return;
	for (TObjectIterator<UInputComponent> It; It; ++It)
	{
		UInputComponent* IC = *It;
		if (!IC || IC->GetWorld() != W) continue;
		TArray<FInputKeyBinding>& KBs = IC->KeyBindings;
		for (int32 i = KBs.Num() - 1; i >= 0; --i)
		{
			if (KBs[i].Chord.Key == EKeys::Escape) KBs.RemoveAt(i);
		}
	}
}

void AQZObjectiveHUD::HandleViewportKey(const FInputKeyEventArgs& Args)
{
	if (Args.Key == EKeys::Escape && Args.Event == IE_Pressed)
	{
		// Runs at the top of UGameViewportClient::InputKey, before the controller's input stack processes the key:
		// latch the press for Tick (works even when WasInputKeyJustPressed misses it) and remove Escape bindings
		// right now so the template's QuitGame node can never fire on this key.
		bEscLatch = true;
		++EscLatchCount;
		StripTemplateEscapeQuit(GetOwningPlayerController());
		StripAllEscapeBindings();
	}
}

void AQZObjectiveHUD::HandleActorSpawned(AActor* Actor)
{
	if (!Actor) return;
	// A new pawn (respawn) or a new view-model actor (weapon / muzzle piece) can carry fresh UShapeComponents
	// that were never guarded; flag a rebuild so GuardHelperShapes() covers them on the very next Tick.
	if (Actor->IsA(APawn::StaticClass()))
	{
		bHelperShapeRescanPending = true;
		return;
	}
	TInlineComponentArray<UShapeComponent*> Shapes(Actor);
	for (UShapeComponent* Sh : Shapes)
	{
		if (Sh && !Sh->bDrawOnlyIfSelected) { bHelperShapeRescanPending = true; break; }
	}
}

int32 AQZObjectiveHUD::CountVisibleHelperShapes() const
{
	int32 N = 0;
	for (const TWeakObjectPtr<UShapeComponent>& WP : HelperShapeComps)
	{
		const UShapeComponent* Sh = WP.Get();
		if (Sh && IsValid(Sh) && Sh->IsRegistered() && !Sh->bHiddenInGame && !Sh->bDrawOnlyIfSelected) ++N;
	}
	return N;
}

void AQZObjectiveHUD::QZDebugSendEscape()
{
	APlayerController* PC = GetOwningPlayerController();
	if (!PC) return;
	const FInputDeviceId Dev = IPlatformInputDeviceMapper::Get().GetDefaultInputDevice();
	PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Escape, IE_Pressed, 1.0f, -1, Dev));
	PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Escape, IE_Released, 0.0f, -1, Dev));
}

FString AQZObjectiveHUD::QZDebugInputInfo() const
{
	FString Out;
	if (APlayerController* PC = GetOwningPlayerController())
	{
		UInputComponent* IC = PC->InputComponent;
		int32 NumEsc = 0;
		if (IC)
		{
			for (const FInputKeyBinding& K : IC->KeyBindings) if (K.Chord.Key == EKeys::Escape) ++NumEsc;
		}
		Out += FString::Printf(TEXT("PC %s IC=%s kb=%d esc=%d; "), *PC->GetClass()->GetName(),
			IC ? *IC->GetClass()->GetName() : TEXT("null"), IC ? IC->KeyBindings.Num() : 0, NumEsc);
		if (APawn* P = PC->GetPawn())
		{
			UInputComponent* PIC = P->InputComponent;
			int32 NE = 0;
			if (PIC)
			{
				for (const FInputKeyBinding& K : PIC->KeyBindings) if (K.Chord.Key == EKeys::Escape) ++NE;
			}
			Out += FString::Printf(TEXT("Pawn %s IC=%s kb=%d esc=%d"), *P->GetClass()->GetName(),
				PIC ? *PIC->GetClass()->GetName() : TEXT("null"), PIC ? PIC->KeyBindings.Num() : 0, NE);
		}
		else Out += TEXT("Pawn null");
	}
	else Out += TEXT("PC null");
	return Out;
}

bool AQZObjectiveHUD::QZDebugMenuMusicPlaying() const
{
	return MenuMusicComp && MenuMusicComp->IsPlaying();
}

void AQZObjectiveHUD::QZDebugReload()
{
	ReloadLevel();
}

void AQZObjectiveHUD::QZDebugStart()
{
	if (Phase == EQZPhase::Menu) StartGame();
}

void AQZObjectiveHUD::QZDebugPause()
{
	if (Phase == EQZPhase::Playing && !bPaused) EnterPause();
}

void AQZObjectiveHUD::QZDebugResume()
{
	if (Phase == EQZPhase::Playing && bPaused) ResumeGame();
}

void AQZObjectiveHUD::QZDebugDeath()
{
	if (Phase == EQZPhase::Playing)
	{
		DeathElapsed = PlayElapsed;
		DeathKills = Kills;
		DeathShownAt = RealNow;
		Phase = EQZPhase::Dead;
		bDebugDeathHold = true;
		DisablePawnInput();
	}
}

void AQZObjectiveHUD::QZDebugSetPlaying()
{
	bDebugDeathHold = false;
	bRevealPending = false;
	Phase = EQZPhase::Playing;
	bPaused = false;
	bInputUnlocked = true;
	PlayStartAt = RealNow;
	PlayElapsed = 0.f;
	HoldMenuWorld(false);
	SetZombiesFrozen(false);
	bHideDuringUi = false;
	HidePlayerModels(false);
	if (UWorld* W = GetWorld()) UGameplayStatics::SetGlobalTimeDilation(W, 1.f);
	EnablePawnInput();
	SetMouseMode(false, false);
	bIgnoreClick = true;
}

void AQZObjectiveHUD::QZDebugVictory()
{
	if (Phase == EQZPhase::Playing)
	{
		VictoryShownAt = RealNow;
		Phase = EQZPhase::Victory;
		DisablePawnInput();
		if (UWorld* W = GetWorld()) UGameplayStatics::SetGlobalTimeDilation(W, 0.0001f);
	}
}

void AQZObjectiveHUD::HoldMenuWorld(bool bHold)
{
	// The template's startup equip sequence must stay completely untouched (not even at
	// 0.0001x dilation, which corrupts the viewmodel pose) until the briefing ends, so
	// the menu/briefing hold the world with a real SetGamePaused(). The HUD ticks while
	// paused (bTickEvenWhenPaused) and the PC is given full paused ticks so the Canvas
	// menu stays interactive.
	UWorld* W = GetWorld();
	if (!W) return;
	if (bHold && !bMenuWorldPaused)
	{
		UGameplayStatics::SetGamePaused(W, true);
		bMenuWorldPaused = true;
	}
	else if (!bHold && bMenuWorldPaused)
	{
		UGameplayStatics::SetGamePaused(W, false);
		bMenuWorldPaused = false;
	}
}

void AQZObjectiveHUD::EnterMenu()
{
	Phase = EQZPhase::Menu;
	bPaused = false;
	bInputUnlocked = false;
	SetPcLives(2);
	Selected = 0;
	PlayElapsed = 0.f;
	bRevealPending = false;
	RevealMontageSeenAt = -1.0;
	bMenuWorldPaused = false;
	bHideDuringUi = true;
	// Hold the template's own startup montage in time until the mission briefing ends.
	// Zombie ticks are parked explicitly as well, so they are inert from the very
	// first frame behind the menu. The world itself is held ~0.5 s later (see Tick)
	// so the template's pawn / viewmodel startup finishes initializing first.
	SetZombiesFrozen(true);
	HidePlayerModels(true);
	DisablePawnInput();
	SetMouseMode(true, true);
	bIgnoreClick = true;
	StartMenuMusic();
}

void AQZObjectiveHUD::StartGame()
{
	PlayUi(SndClick, 1.f);
	StopMenuMusic();
	Phase = EQZPhase::Intro;
	PhaseTime = 0.f;
	IntroStartAt = RealNow;
	bPaused = false;
	bInputUnlocked = false;
	Selected = 0;
	DisablePawnInput();
	// Keep the UI input mode during the briefing (switching to GameOnly while the world
	// is paused makes the editor viewport grab the mouse and stalls ticking for ~1 s);
	// only hide the cursor. GameOnly is applied when gameplay actually starts.
	if (APlayerController* PC = GetOwningPlayerController()) PC->bShowMouseCursor = false;
	HoldMenuWorld(true);
	bHideDuringUi = true;
	HidePlayerModels(true);
	bIgnoreClick = true;
}

void AQZObjectiveHUD::EnterPause()
{
	bPaused = true;
	PauseStartedAt = RealNow;
	Selected = 0;
	PlayUi(SndClick, 0.7f);
	DisablePawnInput();
	SetMouseMode(true, true);
	if (UWorld* W = GetWorld()) UGameplayStatics::SetGlobalTimeDilation(W, 0.0001f);
	bIgnoreClick = true;
}

void AQZObjectiveHUD::ResumeGame()
{
	if (bPaused) PlayStartAt += RealNow - PauseStartedAt;
	bPaused = false;
	PlayUi(SndBack, 0.8f);
	if (UWorld* W = GetWorld()) UGameplayStatics::SetGlobalTimeDilation(W, 1.f);
	EnablePawnInput();
	SetMouseMode(false, false);
	bIgnoreClick = true;
}

void AQZObjectiveHUD::EnterDead()
{
	Phase = EQZPhase::Dead;
	DeathShownAt = RealNow;
	DeathElapsed = PlayElapsed;
	DeathKills = Kills;
	DisablePawnInput();
	SetMouseMode(false, false);
	PlayUi(SndBack, 0.7f);
}

void AQZObjectiveHUD::EnterVictory()
{
	Phase = EQZPhase::Victory;
	VictoryShownAt = RealNow;
	DisablePawnInput();
	SetMouseMode(true, true);
	if (UWorld* W = GetWorld()) UGameplayStatics::SetGlobalTimeDilation(W, 0.0001f);
	bIgnoreClick = true;
	PlayUi(SndClick, 1.f);
}

void AQZObjectiveHUD::ReloadLevel()
{
	if (UWorld* W = GetWorld())
	{
		UGameplayStatics::SetGamePaused(W, false);
		UGameplayStatics::SetGlobalTimeDilation(W, 1.f);
		UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this, true)), true);
	}
}

void AQZObjectiveHUD::HidePlayerModels(bool bHide)
{
	APawn* P = GetPlayerPawn();
	if (!P)
	{
		if (!bHide)
		{
			for (FQZHiddenComp& H : HiddenComps)
			{
				if (USceneComponent* C = H.Comp.Get()) C->SetHiddenInGame(H.bWasHiddenInGame, false);
			}
			HiddenComps.Reset();
			bHideComps = false;
		}
		return;
	}
	if (bHide)
	{
		HiddenComps.Reset();
		TArray<USkeletalMeshComponent*> Comps;
		P->GetComponents<USkeletalMeshComponent>(Comps);
		TArray<AActor*> Attached;
		P->GetAttachedActors(Attached);
		for (AActor* A : Attached)
		{
			if (!A) continue;
			TArray<USkeletalMeshComponent*> Sub;
			A->GetComponents<USkeletalMeshComponent>(Sub);
			Comps.Append(Sub);
		}
		// Hide the view-model meshes together with every scene component attached beneath them, but remember each
		// component's own HiddenInGame flag. Restoring must be per component: a blanket SetHiddenInGame(false, true)
		// re-propagates into template-hidden helper shapes (e.g. the muzzle piece's collision Sphere), turning them into
		// a giant red wireframe sphere in the player's view.
		for (USkeletalMeshComponent* C : Comps)
		{
			if (!C) continue;
			TArray<USceneComponent*> All;
			All.Add(C);
			C->GetChildrenComponents(true, All);
			for (USceneComponent* Sc : All)
			{
				if (!Sc) continue;
				bool bAlready = false;
				for (const FQZHiddenComp& H : HiddenComps) { if (H.Comp.Get() == Sc) { bAlready = true; break; } }
				if (bAlready) continue;
				FQZHiddenComp Entry;
				Entry.Comp = Sc;
				Entry.bWasHiddenInGame = Sc->bHiddenInGame;
				HiddenComps.Add(Entry);
				Sc->SetHiddenInGame(true, false);
			}
		}
		bHideComps = true;
	}
	else
	{
		for (FQZHiddenComp& H : HiddenComps)
		{
			if (USceneComponent* C = H.Comp.Get()) C->SetHiddenInGame(H.bWasHiddenInGame, false);
		}
		HiddenComps.Reset();
		bHideComps = false;
	}
}

void AQZObjectiveHUD::GuardHelperShapes(bool bRebuild)
{
	UWorld* W = GetWorld();
	if (!W) return;
	// A respawn (e.g. the second life) can spawn a brand-new pawn and/or weapon actors: their shape components are
	// new objects that were never guarded. Rebuild the snapshot whenever the pawn changes (and periodically, see Tick).
	APawn* CurPawn = GetPlayerPawn();
	const bool bPawnChanged = (CurPawn != LastGuardedPawn.Get());
	if (bRebuild || bPawnChanged || HelperShapeComps.Num() == 0)
	{
		LastGuardedPawn = CurPawn;
		HelperShapeComps.Reset();
		for (TActorIterator<AActor> It(W); It; ++It)
		{
			AActor* A = *It;
			if (!A) continue;
			TInlineComponentArray<UShapeComponent*> Shapes(A);
			for (UShapeComponent* Sh : Shapes)
			{
				if (Sh) HelperShapeComps.AddUnique(Sh);
			}
		}
	}
	for (TWeakObjectPtr<UShapeComponent>& WP : HelperShapeComps)
	{
		UShapeComponent* Sh = WP.Get();
		if (!Sh) continue;
		// The engine draws a UShapeComponent's debug wireframe (3 circles, ShapeColor) whenever it is not
		// hidden in game. Collision-only shapes (e.g. the muzzle piece's Sphere) are hidden by default, but the
		// template's view-model show/hide helpers call SetHiddenInGame(false) on the weapon components, flipping
		// these shapes visible -> a giant red wireframe sphere in the player's view.
		// Two layers of protection, neither of which touches collision:
		//  1) DrawOnlyIfSelected: the wireframe proxy then only draws when the component is selected (editor only).
		//  2) keep HiddenInGame on, in case anything re-shows it.
		if (!Sh->bDrawOnlyIfSelected)
		{
			Sh->bDrawOnlyIfSelected = true;
			Sh->MarkRenderStateDirty();
		}
		if (!Sh->bHiddenInGame) Sh->SetHiddenInGame(true);
	}
}

void AQZObjectiveHUD::QZDebugListWidgets()
{
	if (!GetWorld()) return;
	TArray<UUserWidget*> Found;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(this, Found, UUserWidget::StaticClass(), false);
	TArray<UWidget*> All;
	for (UUserWidget* UW : Found)
	{
		if (!UW) continue;
		All.AddUnique(UW);
		UE_LOG(LogTemp, Display, TEXT("QZDBG UW %s cls=%s vis=%d"), *UW->GetName(), *UW->GetClass()->GetName(), (int32)UW->GetVisibility());
		if (UW->WidgetTree)
		{
			TArray<UWidget*> Kids;
			UW->WidgetTree->GetAllWidgets(Kids);
			for (UWidget* K : Kids) if (K) All.AddUnique(K);
		}
	}
	UE_LOG(LogTemp, Display, TEXT("QZDBG ===== widgets: %d (uw=%d)"), All.Num(), Found.Num());
	for (UWidget* Wd : All)
	{
		if (!Wd) continue;
		const FVector2D LS = Wd->GetCachedGeometry().GetLocalSize();
		const FVector2D AP = Wd->GetCachedGeometry().GetAbsolutePosition();
		const FVector2D DS = Wd->GetDesiredSize();
		FString Extra;
		if (UImage* Img = Cast<UImage>(Wd))
		{
			UObject* Res = Img->GetBrush().GetResourceObject();
			const FLinearColor C = Img->GetColorAndOpacity();
			Extra += FString::Printf(TEXT(" res=%s col=(%.2f,%.2f,%.2f,%.2f)"), Res ? *Res->GetName() : TEXT("null"), C.R, C.G, C.B, C.A);
		}
		else if (UTextBlock* Tx = Cast<UTextBlock>(Wd))
		{
			Extra += FString::Printf(TEXT(" txt='%s'"), *Tx->GetText().ToString().Left(24));
		}
		UE_LOG(LogTemp, Display, TEXT("QZDBG Wd cls=%s name=%s vis=%d local=%.0fx%.0f abs=%.0f,%.0f des=%.0fx%.0f rop=%.2f sc=%.2f%s%s"),
			*Wd->GetClass()->GetName(), *Wd->GetName(), (int32)Wd->GetVisibility(), LS.X, LS.Y, AP.X, AP.Y, DS.X, DS.Y,
			Wd->GetRenderOpacity(), Wd->GetRenderTransform().Scale.X, *Extra,
			Cast<UUserWidget>(Wd) ? TEXT(" [USERWIDGET]") : TEXT(""));
	}
}

void AQZObjectiveHUD::QZDebugCollapseTemplateWidgets(bool bCollapse)
{
	bDebugWidgetOverride = true;
	bDebugWidgetsHidden = bCollapse;
	SetTemplateHudVisible(!bCollapse);
}

void AQZObjectiveHUD::QZQAShot(const TCHAR* Tag)
{
	const FString Path = FPaths::ProjectSavedDir() / FString::Printf(TEXT("qzqa_%s.png"), Tag);
	FScreenshotRequest::RequestScreenshot(Path, false, false);
	UE_LOG(LogTemp, Display, TEXT("QZQA shot %s"), *Path);
}

void AQZObjectiveHUD::QZQASetHidden(const TCHAR* Key, bool bHide)
{
	UWorld* W = GetWorld();
	if (!W) return;
	const FString K(Key);
	for (TActorIterator<AActor> It(W); It; ++It)
	{
		AActor* A = *It;
		if (!A) continue;
		if (!A->GetClass()->GetName().Contains(K)) continue;
		A->SetActorHiddenInGame(bHide);
	}
}

void AQZObjectiveHUD::QZQATick()
{
	if (bQaDone) return;
	if (Phase == EQZPhase::Menu)
	{
		if (GQzQaWinConfirmInjected)
		{
			GQzQaWinConfirmInjected = false;
			bQaDone = true;
			FFileHelper::SaveStringToFile(FString::Printf(TEXT("WIN3 menu-after-confirm phase=%d\n"), (int32)Phase), *(FPaths::ProjectSavedDir() / TEXT("qzqa_info.txt")), FFileHelper::EEncodingOptions::ForceUTF8, &IFileManager::Get(), EFileWrite::FILEWRITE_Append);
			QZQAShot(TEXT("win_menu"));
			if (APlayerController* PCq = GetOwningPlayerController()) UKismetSystemLibrary::QuitGame(this, PCq, EQuitPreference::Quit, false);
			return;
		}
		if (QaMenuAt == 0.0) QaMenuAt = RealNow;
		if (RealNow - QaMenuAt > 3.0) StartGame();
		return;
	}
	// The "win" probe keeps ticking during Victory (wall-clock driven), every other probe only runs while Playing.
	if (Phase != EQZPhase::Playing && QaPlanMode != 6) return;
	QaT += RealDt;
	UWorld* W = GetWorld();
	if (!W) return;
	if (QaT < 3.0f) return;

	// One-shot plan driven by Saved/qzqa_cmd.txt: "hide <lo> <hi>" | "info <idx>" | "show"
	TArray<AActor*> Actors;
	for (TActorIterator<AActor> It(W); It; ++It) { if (*It) Actors.Add(*It); }
	Actors.Sort([](const AActor& A, const AActor& B) { return A.GetName() < B.GetName(); });

	if (!bQaPlanLoaded)
	{
		bQaPlanLoaded = true;
		FString Cmd;
		FFileHelper::LoadFileToString(Cmd, *(FPaths::ProjectSavedDir() / TEXT("qzqa_cmd.txt")));
		Cmd.TrimStartAndEndInline();
		TArray<FString> Parts;
		Cmd.ParseIntoArray(Parts, TEXT(" "), true);
		if (Parts.Num() >= 1 && Parts[0] == TEXT("hide") && Parts.Num() >= 3)
		{
			QaPlanMode = 1; QaPlanLo = FCString::Atoi(*Parts[1]); QaPlanHi = FCString::Atoi(*Parts[2]);
		}
		else if (Parts.Num() >= 2 && Parts[0] == TEXT("info"))
		{
			QaPlanMode = 2; QaPlanLo = FCString::Atoi(*Parts[1]);
		}
		else if (Parts.Num() >= 3 && Parts[0] == TEXT("hidec"))
		{
			QaPlanMode = 3; QaPlanLo = FCString::Atoi(*Parts[1]); QaPlanName = Parts[2];
		}
		else if (Parts.Num() >= 1 && Parts[0] == TEXT("esc"))
		{
			QaPlanMode = 4;
		}
		else if (Parts.Num() >= 1 && Parts[0] == TEXT("respawn"))
		{
			QaPlanMode = 5;
		}
		else if (Parts.Num() >= 1 && Parts[0] == TEXT("win"))
		{
			QaPlanMode = 6;
		}
		else { QaPlanMode = 0; }
		// Always write the sorted actor list once.
		FString List;
		for (int32 i = 0; i < Actors.Num(); ++i) List += FString::Printf(TEXT("%d\t%s\t%s\n"), i, *Actors[i]->GetClass()->GetName(), *Actors[i]->GetName());
		FFileHelper::SaveStringToFile(List, *(FPaths::ProjectSavedDir() / TEXT("qzqa_actors.txt")), FFileHelper::EEncodingOptions::ForceUTF8);
		if (QaPlanMode == 1)
		{
			for (int32 i = FMath::Max(0, QaPlanLo); i < QaPlanHi && i < Actors.Num(); ++i)
			{
				Actors[i]->SetActorHiddenInGame(true);
			}
		}
		else if (QaPlanMode == 3)
		{
			FString Info;
			if (QaPlanLo >= 0 && QaPlanLo < Actors.Num())
			{
				AActor* A = Actors[QaPlanLo];
				TArray<UActorComponent*> CCs;
				A->GetComponents(CCs);
				for (UActorComponent* C : CCs)
				{
					if (!C) continue;
					Info = FString::Printf(TEXT("%s %s hidden-> "), *A->GetClass()->GetName(), *C->GetName());
					if (C->GetName().Contains(QaPlanName))
					{
						if (UPrimitiveComponent* PCp = Cast<UPrimitiveComponent>(C)) { PCp->SetVisibility(false); PCp->SetHiddenInGame(true); Info += TEXT("HIDE-PRIM"); }
						else if (USceneComponent* SC = Cast<USceneComponent>(C)) { SC->SetVisibility(false, true); Info += TEXT("HIDE-SCENE"); }
						else { C->SetComponentTickEnabled(false); Info += TEXT("TICKOFF"); }
					}
					else Info += TEXT("skip");
					FFileHelper::SaveStringToFile(Info + TEXT("\n"), *(FPaths::ProjectSavedDir() / TEXT("qzqa_info.txt")), FFileHelper::EEncodingOptions::ForceUTF8, &IFileManager::Get(), EFileWrite::FILEWRITE_Append);
				}
				if (Info.IsEmpty()) { }
			}
		}
		else if (QaPlanMode == 2)
		{
			FString Info;
			if (QaPlanLo >= 0 && QaPlanLo < Actors.Num())
			{
				AActor* A = Actors[QaPlanLo];
				Info = FString::Printf(TEXT("%d %s %s loc=%s\n"), QaPlanLo, *A->GetClass()->GetName(), *A->GetName(), *A->GetActorLocation().ToString());
				TArray<UActorComponent*> CCs;
				A->GetComponents(CCs);
				for (UActorComponent* C : CCs) if (C) Info += FString::Printf(TEXT("  comp %s\n"), *C->GetClass()->GetName());
			}
			FFileHelper::SaveStringToFile(Info, *(FPaths::ProjectSavedDir() / TEXT("qzqa_info.txt")), FFileHelper::EEncodingOptions::ForceUTF8);
		}
		QaStage = 1;
		return;
	}
	if (QaPlanMode == 4 || QaPlanMode == 5)
	{
		auto QaRec = [](const FString& S)
		{
			FFileHelper::SaveStringToFile(S + TEXT("\n"), *(FPaths::ProjectSavedDir() / TEXT("qzqa_info.txt")), FFileHelper::EEncodingOptions::ForceUTF8, &IFileManager::Get(), EFileWrite::FILEWRITE_Append);
		};
		if (QaPlanMode == 4)
		{
			// ESC pause / resume probe through the viewport (same entry point as a real key press). The simulated
			// args must carry the real viewport: RemapControllerInput() dereferences it unconditionally.
			UGameViewportClient* VC = W->GetGameViewport();
			FViewport* VP = VC ? static_cast<FViewport*>(VC->Viewport) : nullptr;
			const FInputDeviceId Dev = IPlatformInputDeviceMapper::Get().GetDefaultInputDevice();
			auto SendEsc = [VC, VP, Dev](EInputEvent Ev)
			{
				if (VC && VP) VC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Escape, Ev, Ev == IE_Pressed ? 1.f : 0.f, -1, Dev, false, VP));
			};
			if (QaStage == 1 && !bRevealPending && bInputUnlocked && QaT >= 3.4f) { SendEsc(IE_Pressed); QaStage = 2; return; }
			if (QaStage == 2 && QaT >= 3.55f) { SendEsc(IE_Released); QaStage = 3; return; }
			if (QaStage == 3 && QaT >= 4.3f) { QaRec(FString::Printf(TEXT("ESC1 paused=%d phase=%d latch=%d"), bPaused ? 1 : 0, (int32)Phase, EscLatchCount)); QZQAShot(TEXT("esc_paused")); QaStage = 4; return; }
			if (QaStage == 4 && QaT >= 5.2f) { SendEsc(IE_Pressed); QaStage = 5; return; }
			if (QaStage == 5 && QaT >= 5.35f) { SendEsc(IE_Released); QaStage = 6; return; }
			if (QaStage == 6 && QaT >= 6.1f) { QaRec(FString::Printf(TEXT("ESC2 paused=%d phase=%d latch=%d"), bPaused ? 1 : 0, (int32)Phase, EscLatchCount)); QZQAShot(TEXT("esc_resumed")); QaStage = 7; return; }
			if (QaStage == 7 && QaT >= 6.8f) { QaStage = 8; if (APlayerController* PCq = GetOwningPlayerController()) UKismetSystemLibrary::QuitGame(this, PCq, EQuitPreference::Quit, false); }
			return;
		}
		// respawn: "second life" simulation — unpossess + destroy the pawn, then let the game mode spawn a fresh one
		// (the same pair of steps the template's own respawn performs). Checks the helper-shape guard on new actors.
		if (QaStage == 1 && !bRevealPending && bInputUnlocked && QaT >= 3.4f)
		{
			if (APlayerController* PCq = GetOwningPlayerController())
			{
				APawn* Old = PCq->GetPawn();
				const FString OldName = Old ? Old->GetName() : TEXT("null");
				PCq->UnPossess();
				if (Old) Old->Destroy();
				AGameModeBase* GM = Cast<AGameModeBase>(W->GetAuthGameMode());
				if (GM) GM->RestartPlayer(PCq);
				APawn* NewP = PCq->GetPawn();
				QaRec(FString::Printf(TEXT("RESPAWN1 old=%s new=%s gm=%s"), *OldName, NewP ? *NewP->GetName() : TEXT("null"), GM ? *GM->GetName() : TEXT("null")));
			}
			QaStage = 2; return;
		}
		if (QaStage == 2 && QaT >= 4.2f)
		{
			QaRec(FString::Printf(TEXT("RESPAWN2 shapes=%d visible=%d pawn=%s hp=%.1f"), HelperShapeComps.Num(), CountVisibleHelperShapes(), GetPlayerPawn() ? *GetPlayerPawn()->GetName() : TEXT("null"), GetHealth()));
			QZQAShot(TEXT("respawn1"));
			QaStage = 3; return;
		}
		if (QaStage == 3 && QaT >= 5.6f)
		{
			QaRec(FString::Printf(TEXT("RESPAWN3 shapes=%d visible=%d pawn=%s"), HelperShapeComps.Num(), CountVisibleHelperShapes(), GetPlayerPawn() ? *GetPlayerPawn()->GetName() : TEXT("null")));
			QZQAShot(TEXT("respawn2"));
			QaStage = 4; return;
		}
		if (QaStage == 4 && QaT >= 6.2f)
		{
			QaStage = 5;
			if (APlayerController* PCq = GetOwningPlayerController()) UKismetSystemLibrary::QuitGame(this, PCq, EQuitPreference::Quit, false);
		}
		return;
	}
	if (QaPlanMode == 6)
	{
		auto QaRec = [](const FString& S)
		{
			FFileHelper::SaveStringToFile(S + TEXT("\n"), *(FPaths::ProjectSavedDir() / TEXT("qzqa_info.txt")), FFileHelper::EEncodingOptions::ForceUTF8, &IFileManager::Get(), EFileWrite::FILEWRITE_Append);
		};
		// win: "last zombie killed with the trigger still held" — EnterVictory() is called while the button is down
		// (bPrevMouseDown=true models the held trigger; the next Tick sees bDown=false as the release frame).
		if (QaStage == 1 && !bRevealPending && bInputUnlocked && QaT >= 3.4f)
		{
			EnterVictory();
			QaRec(FString::Printf(TEXT("WIN0 entered phase=%d ignore=%d alive=%d"), (int32)Phase, bIgnoreClick ? 1 : 0, AliveZombies));
			bPrevMouseDown = true;
			QaStage = 2; return;
		}
		if (QaStage == 2 && QaT >= 3.55f)
		{
			QaRec(FString::Printf(TEXT("WIN1 release-frame phase=%d ignore=%d prev=%d age=%.2f"), (int32)Phase, bIgnoreClick ? 1 : 0, bPrevMouseDown ? 1 : 0, (float)(RealNow - VictoryShownAt)));
			// an early click (age < 0.5 s) must be swallowed by the minimum-display guard
			bIgnoreClick = false; bPrevMouseDown = true;
			QaRec(TEXT("WIN1b early-click-inject"));
			QaStage = 3; return;
		}
		if (QaStage == 3 && QaT >= 4.1f)
		{
			QaRec(FString::Printf(TEXT("WIN2 after-early-click phase=%d ignore=%d prev=%d age=%.2f"), (int32)Phase, bIgnoreClick ? 1 : 0, bPrevMouseDown ? 1 : 0, (float)(RealNow - VictoryShownAt)));
			if (Phase == EQZPhase::Victory) QZQAShot(TEXT("win_victory"));
			QaStage = 4; return;
		}
		if (QaStage == 4 && QaT >= 4.7f)
		{
			// a fresh confirm click after the 0.5 s guard must still return to the main menu (as designed)
			GQzQaWinConfirmInjected = true;
			bIgnoreClick = false; bPrevMouseDown = true;
			QaRec(FString::Printf(TEXT("WIN2b confirm-inject phase=%d age=%.2f"), (int32)Phase, (float)(RealNow - VictoryShownAt)));
			QaStage = 5; return;
		}
		if (QaStage == 5 && QaT >= 6.0f)
		{
			// still here => the confirm click did not reload the level
			QaRec(FString::Printf(TEXT("WIN4 confirm-failed phase=%d ignore=%d prev=%d age=%.2f"), (int32)Phase, bIgnoreClick ? 1 : 0, bPrevMouseDown ? 1 : 0, (float)(RealNow - VictoryShownAt)));
			QaStage = 6;
			if (APlayerController* PCq = GetOwningPlayerController()) UKismetSystemLibrary::QuitGame(this, PCq, EQuitPreference::Quit, false);
			return;
		}
		return;
	}
	if (QaStage == 1 && QaT >= 4.2f)
	{
		QZQAShot(QaPlanMode == 1 ? TEXT("bisect") : TEXT("plan"));
		QaStage = 2;
		return;
	}
	if (QaStage == 2 && QaT >= 5.4f)
	{
		QaStage = 3;
		if (APlayerController* PCq = GetOwningPlayerController())
		{
			UKismetSystemLibrary::QuitGame(this, PCq, EQuitPreference::Quit, false);
		}
	}
}

#include "QZObjectiveHUD_UI.inl"
