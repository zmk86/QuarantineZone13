#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "Containers/Ticker.h"
#include "QZObjectiveHUD.generated.h"

class UTexture2D;
class UFont;
class USoundBase;
class UAudioComponent;
class USkeletalMeshComponent;
class UShapeComponent;
class UUserWidget;
struct FInputKeyEventArgs;

UENUM()
enum class EQZPhase : uint8
{
	Menu,
	Intro,
	Playing,
	Dead,
	Victory
};

/**
 * Quarantine Zone 13 presentation + game-flow layer.
 *
 * All menu / objective / pause / death / victory states live here in one explicit
 * state machine, completely separated from the weapon and zombie Blueprints.
 * The menu and mission briefing hold the world paused (SetGamePaused) so the
 * template's own startup animation never plays behind the UI; when gameplay
 * begins the world is unpaused and the template equips/racks the rifle naturally
 * exactly once. Pawn input is disabled outside gameplay so a UI click can never
 * leak into "fire weapon".
 */
UCLASS()
class QUARANTINEZONE13_API AQZObjectiveHUD : public AHUD
{
	GENERATED_BODY()

public:
	AQZObjectiveHUD();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void DrawHUD() override;

	// QA hooks callable from editor automation (safe no-ops for players).
	UFUNCTION(BlueprintCallable, Category = "QZ|QA") void QZDebugStart();
	UFUNCTION(BlueprintCallable, Category = "QZ|QA") void QZDebugPause();
	UFUNCTION(BlueprintCallable, Category = "QZ|QA") void QZDebugResume();
	UFUNCTION(BlueprintCallable, Category = "QZ|QA") void QZDebugDeath();
	UFUNCTION(BlueprintCallable, Category = "QZ|QA") void QZDebugVictory();
	UFUNCTION(BlueprintCallable, Category = "QZ|QA") void QZDebugSetPlaying();
	UFUNCTION(BlueprintCallable, Category = "QZ|QA") int32 QZDebugGetPhase() const { return (int32)Phase; }
	UFUNCTION(BlueprintCallable, Category = "QZ|QA") float QZDebugGetHealth() const { return GetHealth(); }
	UFUNCTION(BlueprintCallable, Category = "QZ|QA") int32 QZDebugGetLives() const { return GetLives(); }
	UFUNCTION(BlueprintCallable, Category = "QZ|QA") int32 QZDebugGetAlive() const { return AliveZombies; }
	UFUNCTION(BlueprintCallable, Category = "QZ|QA") bool QZDebugMenuMusicPlaying() const;
	UFUNCTION(BlueprintCallable, Category = "QZ|QA") void QZDebugReload();
	UFUNCTION(BlueprintCallable, Category = "QZ|QA") float QZDebugGetPhaseTime() const { return PhaseTime; }
	UFUNCTION(BlueprintCallable, Category = "QZ|QA") int32 QZDebugGetDrawCount() const { return DrawHudCalls; }
	UFUNCTION(BlueprintCallable, Category = "QZ|QA") int32 QZDebugGetLastDrawPhase() const { return LastDrawnPhase; }
	UFUNCTION(BlueprintCallable, Category = "QZ|QA") float QZDebugGetLastIntroAlpha() const { return LastIntroAlpha; }
	UFUNCTION(BlueprintCallable, Category = "QZ|QA") int32 QZDebugGetPumpCalls() const { return PumpCalls; }
	UFUNCTION(BlueprintCallable, Category = "QZ|QA") int32 QZDebugGetPumpTicks() const { return PumpTicks; }
	UFUNCTION(BlueprintCallable, Category = "QZ|QA") void QZDebugListWidgets();
	UFUNCTION(BlueprintCallable, Category = "QZ|QA") void QZDebugCollapseTemplateWidgets(bool bCollapse);
	UFUNCTION(BlueprintCallable, Category = "QZ|QA") void QZDebugSendEscape();
	UFUNCTION(BlueprintCallable, Category = "QZ|QA") FString QZDebugInputInfo() const;
	UFUNCTION(BlueprintCallable, Category = "QZ|QA") bool QZDebugIsPaused() const { return bPaused; }
	void QZQADump(const TCHAR* Tag);
	void QZQATick();
	void QZQASetHidden(const TCHAR* Key, bool bHide);
	void QZQAShot(const TCHAR* Tag);

private:
	// ---- flow state ----
	EQZPhase Phase = EQZPhase::Menu;
	bool bPaused = false;
	bool bInputUnlocked = false;
	float PhaseTime = 0.f;
	double IntroStartAt = 0.0;
	double PlayStartAt = 0.0;
	double PauseStartedAt = 0.0;
	bool bDebugDeathHold = false;
	float PlayElapsed = 0.f;
	double DeathShownAt = 0.0;
	double VictoryShownAt = 0.0;
	bool bMenuWorldPaused = false;
	bool bPcPausedTickSet = false;
	bool bPumpReentry = false;
	FTSTicker::FDelegateHandle PausePumpHandle;
	bool PauseUiPump(float DeltaTime);
	int32 PumpCalls = 0;
	int32 PumpTicks = 0;
	bool bHideDuringUi = false;
	bool bDebugWidgetOverride = false;
	bool bDebugWidgetsHidden = false;
	bool bQaMode = false;
	int32 QaStage = 0;
	float QaCollapseAt = 0.f;
	float QaT = 0.f;
	bool bQaDone = false;
	double QaMenuAt = 0.0;
	TArray<TWeakObjectPtr<AActor>> QaHiddenActors;
	bool bQaPlanLoaded = false;
	int32 QaPlanMode = 0;
	int32 QaPlanLo = 0;
	int32 QaPlanHi = 0;
	FString QaPlanName;
	bool bRevealPending = false;
	double RevealStartAt = 0.0;
	double RevealMontageSeenAt = -1.0;
	int32 Selected = 0;
	int32 TotalZombies = 50;
	int32 AliveZombies = 50;
	int32 Kills = 0;
	float ZombieRefresh = 0.f;
	bool bPrevMouseDown = false;
	bool bIgnoreClick = true;
	bool bFlowStarted = false;
	bool bHideComps = false;
	float DeathElapsed = 0.f;
	int32 DeathKills = 0;

	// Snapshot of the player's view-model scene components hidden during the intro: remembers each component's own
	// HiddenInGame flag so un-hiding restores it exactly (never blanket-flip hidden helper shapes visible).
	struct FQZHiddenComp
	{
		TWeakObjectPtr<USceneComponent> Comp;
		bool bWasHiddenInGame = false;
	};
	TArray<FQZHiddenComp> HiddenComps;
	// Collision-only helper shapes (UShapeComponent) must never draw in game; see GuardHelperShapes().
	TArray<TWeakObjectPtr<UShapeComponent>> HelperShapeComps;
	double HelperShapeGuardAt = -10.0;
	double HelperShapeRescanAt = -10.0;
	TWeakObjectPtr<APawn> LastGuardedPawn;
	// Any actor spawned after gameplay started (e.g. the respawned weapon / muzzle of the second life) may bring
	// fresh helper shape components; the spawn handler flags a rebuild so they are hidden within the same frame.
	bool bHelperShapeRescanPending = false;
	FDelegateHandle ActorSpawnedHandle;
	void HandleActorSpawned(AActor* Actor);
	int32 CountVisibleHelperShapes() const;
	// Viewport-level Escape hook: latches every real ESC press before the controller's input stack runs and
	// removes any Escape -> QuitGame binding the instant the key arrives.
	bool bEscHookBound = false;
	bool bEscLatch = false;
	double EscEchoIgnoreUntil = -10.0;
	int32 EscLatchCount = 0;
	void HandleViewportKey(const FInputKeyEventArgs& Args);
	void StripAllEscapeBindings();
	TArray<TWeakObjectPtr<APawn>> FrozenZombies;
	TArray<TWeakObjectPtr<AController>> FrozenZombieControllers;
	TArray<TWeakObjectPtr<UAudioComponent>> PausedAudios;
	TArray<TWeakObjectPtr<UUserWidget>> TemplateWidgets;

	// ---- assets ----
	UPROPERTY() TObjectPtr<UTexture2D> TexKeyArt;
	UPROPERTY() TObjectPtr<UTexture2D> TexTitleOverlay;
	UPROPERTY() TObjectPtr<UTexture2D> TexDeathOverlay;
	UPROPERTY() TObjectPtr<UTexture2D> TexPauseOverlay;
	UPROPERTY() TObjectPtr<UTexture2D> TexVictoryOverlay;
	UPROPERTY() TObjectPtr<UTexture2D> TexTrackerPanel;
	UPROPERTY() TObjectPtr<UFont> FontSerifHeavy;
	UPROPERTY() TObjectPtr<UFont> FontSerifBold;
	UPROPERTY() TObjectPtr<UFont> FontSansBold;
	UPROPERTY() TObjectPtr<UFont> FontSansRegular;
	UPROPERTY() TObjectPtr<UFont> FontStaat;
	UPROPERTY() TObjectPtr<USoundBase> SndMenuMusic;
	UPROPERTY() TObjectPtr<USoundBase> SndClick;
	UPROPERTY() TObjectPtr<USoundBase> SndBack;
	UPROPERTY() TObjectPtr<USoundBase> SndHover;
	UPROPERTY() TObjectPtr<USoundBase> SndEquip;
	UPROPERTY() TObjectPtr<UAudioComponent> MenuMusicComp;

	// ---- layout cache ----
	float S = 1.f;
	float OX = 0.f;
	float OY = 0.f;
	// Wall-clock timebase must stay double: the float mantissa cannot represent
	// FPlatformTime::Seconds() finely enough on long-uptime machines (2 s steps).
	double RealNow = 0.0;
	float RealDt = 0.f;

	// ---- helpers ----
	void LoadAssets();
	void PlayUi(USoundBase* Sound, float Volume = 1.f);
	void StartMenuMusic();
	void StopMenuMusic();
	void EnterMenu();
	void StartGame();
	void EnterPause();
	void ResumeGame();
	void EnterDead();
	void EnterVictory();
	void ReloadLevel();
	void SetMouseMode(bool bCursor, bool bGameAndUi);
	void DisablePawnInput();
	void EnablePawnInput();
	void HidePlayerModels(bool bHide);
	void GuardHelperShapes(bool bRebuild);
	bool IsEquipMontageActive() const;
	void TickReveal();
	void FinishReveal();
	void SetZombiesFrozen(bool bFreeze);
	void HoldMenuWorld(bool bHold);
	void SetPcLives(int32 NewLives);
	void SetTemplateHudVisible(bool bShow);
	void StripTemplateEscapeQuit(APlayerController* PC);
	int32 NativeHudState = -1;
	int32 DrawHudCalls = 0;
	int32 LastDrawnPhase = -1;
	float LastIntroAlpha = -1.f;
	float HudScanCooldown = 0.f;
	void RefreshZombieCount();
	int32 GetLives() const;
	float GetHealth() const;
	APawn* GetPlayerPawn() const;

	// drawing
	void QZRect(float X, float Y, float W, float H, const FLinearColor& C);
	void QZText(const FString& Text, UFont* Font, float X, float Y, float Height, const FLinearColor& C, float AlignX = 0.f);
	void QZTextW(const FString& Text, UFont* Font, float X, float Y, float Width, float Height, const FLinearColor& C);
	void QZFullTex(UTexture2D* Tex, const FLinearColor& Tint = FLinearColor::White);
	void DrawBackdropTexture(UTexture2D* Tex, const FLinearColor& Tint);
	void DrawMenu();
	void DrawPause();
	void DrawIntro();
	void DrawGameHud();
	void DrawDeath();
	void DrawVictory();
	void DrawDimmer(float Alpha);
	bool MouseIn(float X, float Y, float W, float H, float& OutMX, float& OutMY) const;
	FString FormatTime(float Seconds) const;
};
