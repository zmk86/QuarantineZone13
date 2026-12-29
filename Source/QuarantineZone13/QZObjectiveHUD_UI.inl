void AQZObjectiveHUD::QZQADump(const TCHAR* Tag)
{
	FString Out;
	Out += FString::Printf(TEXT("==== QZQA %s t=%.2f\n"), Tag, PlayElapsed);
	TArray<UUserWidget*> Found;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(this, Found, UUserWidget::StaticClass(), false);
	TArray<UWidget*> All;
	for (UUserWidget* UW : Found)
	{
		if (!UW) continue;
		All.AddUnique(UW);
		Out += FString::Printf(TEXT("UW %s %s vis=%d\n"), *UW->GetName(), *UW->GetClass()->GetName(), (int32)UW->GetVisibility());
		if (UW->WidgetTree)
		{
			TArray<UWidget*> Kids;
			UW->WidgetTree->GetAllWidgets(Kids);
			for (UWidget* K : Kids) if (K) All.AddUnique(K);
		}
	}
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
			Extra = FString::Printf(TEXT(" res=%s col=%.2f,%.2f,%.2f,%.2f"), Res ? *Res->GetName() : TEXT("null"), C.R, C.G, C.B, C.A);
		}
		else if (UTextBlock* Tx = Cast<UTextBlock>(Wd))
		{
			Extra = FString::Printf(TEXT(" txt='%s'"), *Tx->GetText().ToString().Left(20));
		}
		Out += FString::Printf(TEXT("Wd %s %s vis=%d local=%.0fx%.0f abs=%.0f,%.0f des=%.0fx%.0f op=%.2f%s\n"),
			*Wd->GetClass()->GetName(), *Wd->GetName(), (int32)Wd->GetVisibility(), LS.X, LS.Y, AP.X, AP.Y, DS.X, DS.Y, Wd->GetRenderOpacity(), *Extra);
	}
	if (UWorld* W = GetWorld())
	{
		APawn* P = GetPlayerPawn();
		const FVector PL = P ? P->GetActorLocation() : FVector::ZeroVector;
		FVector CamLoc = PL;
		if (APlayerController* PCam = GetOwningPlayerController())
		{
			if (PCam->PlayerCameraManager) CamLoc = PCam->PlayerCameraManager->GetCameraLocation();
		}
		Out += FString::Printf(TEXT("CAM %.1f,%.1f,%.1f PLAYER %.1f,%.1f,%.1f\n"), CamLoc.X, CamLoc.Y, CamLoc.Z, PL.X, PL.Y, PL.Z);
		TMap<FString, int32> Hist;
		for (TActorIterator<AActor> It(W); It; ++It)
		{
			AActor* A = *It; if (!A) continue;
			const FString CN = A->GetClass()->GetName();
			Hist.FindOrAdd(CN)++;
			const float D = (float)FVector::Dist(A->GetActorLocation(), PL);
			if (D < 2500.f)
			{
				TArray<UActorComponent*> CCs;
				A->GetComponents(CCs);
				FString Comps;
				for (UActorComponent* C : CCs) if (C) { Comps += C->GetClass()->GetName(); Comps += TEXT("|"); }
				const bool bInteresting = D < 300.f || Comps.Contains(TEXT("Niagara")) || Comps.Contains(TEXT("Widget")) || Comps.Contains(TEXT("Particle"))
					|| Comps.Contains(TEXT("TextRender")) || Comps.Contains(TEXT("Decal")) || Comps.Contains(TEXT("Spline")) || Comps.Contains(TEXT("Sphere"));
				if (bInteresting)
				{
					const FString AName = A->GetName();
					Out += FString::Printf(TEXT("A dist=%.0f %s name=%s comps=%s\n"), D, *CN, *AName, *Comps.Left(300));
				}
				// visible primitive components near the camera
				for (UActorComponent* C : CCs)
				{
					UPrimitiveComponent* PCp = Cast<UPrimitiveComponent>(C);
					if (!PCp) continue;
					const float CD = (float)FVector::Dist(PCp->Bounds.Origin, CamLoc);
					if (CD > 700.f && PCp->Bounds.SphereRadius < 150.f) continue;
					const bool bVis = PCp->IsVisible();
					FString MeshName;
					if (UPrimitiveComponent* PC1 = PCp)
					{
						if (UStaticMeshComponent* SMS = Cast<UStaticMeshComponent>(PC1))
						{
							if (SMS->GetStaticMesh()) MeshName = SMS->GetStaticMesh()->GetName();
						}
						else if (USkeletalMeshComponent* SKS = Cast<USkeletalMeshComponent>(PC1))
						{
							if (SKS->GetSkeletalMeshAsset()) MeshName = SKS->GetSkeletalMeshAsset()->GetName();
						}
					}
					UMaterialInterface* Mat0 = PCp->GetMaterial(0);
					Out += FString::Printf(TEXT("PC vis=%d actor=%s comp=%s mesh=%s mat0=%s rad=%.0f dist=%.0f origin=%.0f,%.0f,%.0f scale=%.2f,%.2f,%.2f\n"),
						bVis ? 1 : 0, *CN, *PCp->GetName(), *MeshName, Mat0 ? *Mat0->GetName() : TEXT("null"),
						PCp->Bounds.SphereRadius, CD, PCp->Bounds.Origin.X, PCp->Bounds.Origin.Y, PCp->Bounds.Origin.Z,
						PCp->GetComponentScale().X, PCp->GetComponentScale().Y, PCp->GetComponentScale().Z);
				}
			}
		}
		FString HistStr;
		for (const TPair<FString, int32>& KV : Hist)
		{
			if (KV.Value <= 3) HistStr += FString::Printf(TEXT("%s x%d; "), *KV.Key, KV.Value);
		}
		Out += TEXT("HIST rare: ") + HistStr + TEXT("\n");
		if (P)
		{
			TArray<USkeletalMeshComponent*> SMs;
			P->GetComponents<USkeletalMeshComponent>(SMs);
			for (USkeletalMeshComponent* M : SMs)
			{
				if (!M) continue;
				Out += FString::Printf(TEXT("PAWNSK %s mesh=%s visible=%d hidden=%d\n"), *M->GetName(),
					M->GetSkeletalMeshAsset() ? *M->GetSkeletalMeshAsset()->GetName() : TEXT("null"), M->IsVisible() ? 1 : 0, M->bHiddenInGame ? 1 : 0);
			}
			TArray<AActor*> Att;
			P->GetAttachedActors(Att);
			for (AActor* AA : Att) if (AA) Out += FString::Printf(TEXT("PAWNATT %s %s\n"), *AA->GetClass()->GetName(), *AA->GetName());
			TArray<UCameraComponent*> Cams;
			P->GetComponents(Cams);
			for (UCameraComponent* Cam : Cams)
			{
				if (!Cam) continue;
				Out += FString::Printf(TEXT("CAM %s fov=%.1f ppw=%.2f blendables=%d hp=%.1f\n"), *Cam->GetName(), Cam->FieldOfView, Cam->PostProcessBlendWeight,
					Cam->PostProcessSettings.WeightedBlendables.Array.Num(), GetHealth());
				for (const FWeightedBlendable& WB : Cam->PostProcessSettings.WeightedBlendables.Array)
				{
					Out += FString::Printf(TEXT("  CAMPPB w=%.2f obj=%s\n"), WB.Weight, WB.Object ? *WB.Object->GetName() : TEXT("null"));
				}
			}
		}
		for (TActorIterator<APostProcessVolume> It(W); It; ++It)
		{
			APostProcessVolume* V = *It;
			if (!V) continue;
			Out += FString::Printf(TEXT("PPV %s unbound=%d w=%.2f enabled=%d blendables=%d\n"), *V->GetName(), V->bUnbound ? 1 : 0, V->BlendWeight, V->bEnabled ? 1 : 0, V->Settings.WeightedBlendables.Array.Num());
			for (const FWeightedBlendable& WB : V->Settings.WeightedBlendables.Array)
			{
				Out += FString::Printf(TEXT("  PPVB w=%.2f obj=%s\n"), WB.Weight, WB.Object ? *WB.Object->GetName() : TEXT("null"));
			}
		}
	}
	FFileHelper::SaveStringToFile(Out, *(FPaths::ProjectSavedDir() / TEXT("qzqa.txt")), FFileHelper::EEncodingOptions::ForceUTF8, &IFileManager::Get(), EFileWrite::FILEWRITE_Append);
	UE_LOG(LogTemp, Display, TEXT("QZQA dump %s written %d chars"), Tag, Out.Len());
}

void AQZObjectiveHUD::SetTemplateHudVisible(bool bShow)
{
	if (bDebugWidgetOverride) bShow = !bDebugWidgetsHidden;
	// Every UMG widget in this project belongs to the RAR template HUD (health, ammo, weapon,
	// crosshair, damage indicators). QZ's own UI is pure Canvas, so all user widgets can be
	// hidden outside gameplay without depending on Blueprint class names.
	// The template periodically re-shows its own widgets, so visibility is enforced every frame
	// on cached widgets, and the cache is refreshed twice a second (or on any expiry).
	const ESlateVisibility Target = bShow ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed;
	HudScanCooldown -= RealDt;
	bool bNeedScan = (TemplateWidgets.Num() == 0) || (HudScanCooldown <= 0.f);
	if (!bNeedScan)
	{
		for (TWeakObjectPtr<UUserWidget>& W : TemplateWidgets)
		{
			if (!W.IsValid()) { bNeedScan = true; break; }
		}
	}
	if (bNeedScan)
	{
		HudScanCooldown = 0.4f;
		TArray<UUserWidget*> Widgets;
		UWidgetBlueprintLibrary::GetAllWidgetsOfClass(this, Widgets, UUserWidget::StaticClass(), false);
		TemplateWidgets.Reset();
		for (UUserWidget* W : Widgets)
		{
			if (W) TemplateWidgets.Add(W);
		}
	}
	for (TWeakObjectPtr<UUserWidget>& W : TemplateWidgets)
	{
		if (UUserWidget* Widget = W.Get())
		{
			if (Widget->GetVisibility() != Target)
			{
				Widget->SetVisibility(Target);
			}
		}
	}
	NativeHudState = bShow ? 1 : 0;
}

bool AQZObjectiveHUD::IsEquipMontageActive() const
{
	APawn* P = GetPlayerPawn();
	if (!P) return false;
	TArray<USkeletalMeshComponent*> Comps;
	P->GetComponents<USkeletalMeshComponent>(Comps);
	for (USkeletalMeshComponent* C : Comps)
	{
		if (!C || !C->GetName().Contains(TEXT("Arms"))) continue;
		if (UAnimInstance* AI = C->GetAnimInstance())
		{
			if (UAnimMontage* M = AI->GetCurrentActiveMontage())
			{
				return M->GetName().Contains(TEXT("PCH_AssaultRifle_Equip"));
			}
		}
	}
	return false;
}

void AQZObjectiveHUD::SetZombiesFrozen(bool bFreeze)
{
	UWorld* W = GetWorld();
	if (!W) return;
	if (bFreeze)
	{
		if (FrozenZombies.Num() > 0) return;
		for (TActorIterator<APawn> It(W); It; ++It)
		{
			APawn* A = *It;
			if (!A || !IsValid(A)) continue;
			if (!A->GetClass()->GetName().StartsWith(TEXT("Monster_NBC"))) continue;
			A->SetActorTickEnabled(false);
			if (UCharacterMovementComponent* M = Cast<UCharacterMovementComponent>(A->GetMovementComponent()))
			{
				M->StopMovementImmediately();
				M->SetComponentTickEnabled(false);
			}
			if (AController* Ctrl = A->GetController())
			{
				Ctrl->SetActorTickEnabled(false);
				FrozenZombieControllers.Add(Ctrl);
			}
			TArray<UAudioComponent*> Audios;
			A->GetComponents<UAudioComponent>(Audios);
			for (UAudioComponent* Au : Audios)
			{
				if (Au)
				{
					Au->SetPaused(true);
					PausedAudios.Add(Au);
				}
			}
			FrozenZombies.Add(A);
		}
	}
	else
	{
		for (TWeakObjectPtr<APawn>& Wp : FrozenZombies)
		{
			if (APawn* A = Wp.Get())
			{
				A->SetActorTickEnabled(true);
				if (UCharacterMovementComponent* M = Cast<UCharacterMovementComponent>(A->GetMovementComponent()))
				{
					M->SetComponentTickEnabled(true);
				}
			}
		}
		for (TWeakObjectPtr<AController>& Wc : FrozenZombieControllers)
		{
			if (AController* C = Wc.Get()) C->SetActorTickEnabled(true);
		}
		for (TWeakObjectPtr<UAudioComponent>& Wa : PausedAudios)
		{
			if (UAudioComponent* Au = Wa.Get()) Au->SetPaused(false);
		}
		FrozenZombies.Reset();
		FrozenZombieControllers.Reset();
		PausedAudios.Reset();
	}
}

void AQZObjectiveHUD::TickReveal()
{
	if (!bRevealPending) return;
	const float Rel = (float)(RealNow - RevealStartAt);
	const bool bActive = IsEquipMontageActive();
	{
		static double LastDbg = 0.0;
		if (RealNow - LastDbg > 0.25)
		{
			LastDbg = RealNow;
			UE_LOG(LogTemp, Display, TEXT("QZDBG reveal rel=%.2f active=%d seen=%d"), Rel, bActive ? 1 : 0, RevealMontageSeenAt >= 0.0 ? 1 : 0);
		}
	}
	if (bActive) RevealMontageSeenAt = RealNow;
	if (RevealMontageSeenAt >= 0.0 && !bActive && RealNow - RevealMontageSeenAt >= 0.08)
	{
		FinishReveal();
		return;
	}
	if (Rel > 6.5f)
	{
		FinishReveal();
	}
}

void AQZObjectiveHUD::FinishReveal()
{
	UE_LOG(LogTemp, Display, TEXT("QZDBG FinishReveal rel=%.2f seen=%d"), (float)(RealNow - RevealStartAt), RevealMontageSeenAt >= 0.0 ? 1 : 0);
	bRevealPending = false;
	bInputUnlocked = true;
	PlayStartAt = RealNow;
	PlayElapsed = 0.f;
	SetZombiesFrozen(false);
	EnablePawnInput();
	SetMouseMode(false, false);
	bIgnoreClick = true;
}

void AQZObjectiveHUD::SetPcLives(int32 NewLives)
{
	if (APlayerController* PC = GetOwningPlayerController())
	{
		if (FProperty* Pr = PC->GetClass()->FindPropertyByName(FName(TEXT("Lives"))))
		{
			if (FIntProperty* IP = CastField<FIntProperty>(Pr)) IP->SetPropertyValue_InContainer(PC, NewLives);
			else if (FFloatProperty* FP = CastField<FFloatProperty>(Pr)) FP->SetPropertyValue_InContainer(PC, (float)NewLives);
		}
	}
}

void AQZObjectiveHUD::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const double NowSec = FPlatformTime::Seconds();
	RealDt = (float)FMath::Clamp(NowSec - RealNow, 0.0, 1.0);
	RealNow = NowSec;
	if (bQaMode) QZQATick();

	APlayerController* PC = GetOwningPlayerController();
	if (!PC) return;
	if (!bEscHookBound)
	{
		// The viewport client may only exist after the HUD's BeginPlay on some start-up paths: retry until bound.
		if (UGameViewportClient* VC = GetWorld() ? GetWorld()->GetGameViewport() : nullptr)
		{
			VC->OnInputKey().AddUObject(this, &AQZObjectiveHUD::HandleViewportKey);
			bEscHookBound = true;
		}
	}
	StripTemplateEscapeQuit(PC);
	// ESC press this frame: either the regular just-pressed query or the viewport-level latch (guaranteed even if
	// the controller's own query misses the key). One press = one action: a latched press is authoritative and
	// suppresses the controller's own WasInputKeyJustPressed echo for that same physical press (it can show up one
	// frame later), otherwise the press would toggle pause and then immediately un-toggle it.
	bool bEscPressed = false;
	if (bEscLatch)
	{
		bEscLatch = false;
		bEscPressed = true;
		EscEchoIgnoreUntil = RealNow + 0.3;
	}
	else if (RealNow >= EscEchoIgnoreUntil && PC->WasInputKeyJustPressed(EKeys::Escape))
	{
		bEscPressed = true;
	}
	if (!bPcPausedTickSet)
	{
		bPcPausedTickSet = true;
		// Keep menu hover / clicks alive while the menu holds the world paused.
		if (FProperty* P = PC->GetClass()->FindPropertyByName(FName(TEXT("bShouldPerformFullTickWhenPaused"))))
		{
			if (FBoolProperty* BP = CastField<FBoolProperty>(P)) BP->SetPropertyValue_InContainer(PC, true);
		}
	}
	if (!bFlowStarted)
	{
		bFlowStarted = true;
		EnterMenu();
	}
	if (!GetPlayerPawn())
	{
		// Pawn may spawn one frame after the HUD.
		DisablePawnInput();
	}
	if (RealNow - HelperShapeGuardAt > 0.25)
	{
		HelperShapeGuardAt = RealNow;
		StripAllEscapeBindings();
		// Periodic full rescan so shape components spawned after gameplay started (respawned weapon / attachments)
		// are picked up even when the pawn instance itself is reused.
		const bool bRescan = (RealNow - HelperShapeRescanAt > 2.0);
		if (bRescan) HelperShapeRescanAt = RealNow;
		GuardHelperShapes(bRescan);
	}
	else if (GetPlayerPawn() != LastGuardedPawn.Get())
	{
		// Pawn swapped (respawn): rebuild the shape snapshot in the same tick, no waiting for the 0.25 s guard.
		HelperShapeGuardAt = RealNow;
		HelperShapeRescanAt = RealNow;
		GuardHelperShapes(false);
	}
	else if (bHelperShapeRescanPending)
	{
		// Something spawned this frame (new pawn / new weapon actor): rescan immediately.
		bHelperShapeRescanPending = false;
		HelperShapeGuardAt = RealNow;
		HelperShapeRescanAt = RealNow;
		GuardHelperShapes(true);
	}
	if (Phase == EQZPhase::Menu && !bMenuWorldPaused)
	{
		// Let the template's startup run for 0.5 s of world time (pawn/PC/components
		// initialize, Jump_End finishes) before pausing: pausing on the very first frame
		// corrupts the later equip sequence (broken viewmodel pose). The equip montage
		// itself starts at ~0.78 s, so it is still fully queued for after the briefing.
		if (UWorld* W = GetWorld())
		{
			UE_LOG(LogTemp, Display, TEXT("QZDBG menu-tick world=%.3f dt=%.3f"), W->GetTimeSeconds(), DeltaSeconds);
			if (W->GetTimeSeconds() >= 0.5f)
			{
				HoldMenuWorld(true);
				UE_LOG(LogTemp, Display, TEXT("QZDBG menu-hold at world=%.3f"), W->GetTimeSeconds());
			}
		}
	}
	if ((Phase == EQZPhase::Menu || Phase == EQZPhase::Intro) && bHideDuringUi && !bHideComps)
	{
		// Pawn may not have existed during EnterMenu; hide as soon as it is available.
		HidePlayerModels(true);
	}

	const bool bDown = PC->IsInputKeyDown(EKeys::LeftMouseButton);
	SetTemplateHudVisible(Phase == EQZPhase::Playing && !bPaused);
	if (bIgnoreClick)
	{
		// The release that ends the "ignored" press must not be reused as a confirm-click on the next screen:
		// clear bPrevMouseDown together with the latch (fixes "last shot released -> victory skipped -> menu").
		if (!bDown) { bIgnoreClick = false; bPrevMouseDown = false; }
	}
	const bool bClickUp = (!bIgnoreClick && bPrevMouseDown && !bDown);
	bPrevMouseDown = bDown;

	float MX = 0.f, MY = 0.f;
	PC->GetMousePosition(MX, MY);
	const float DX = (MX - OX) / FMath::Max(S, 0.001f);
	const float DY = (MY - OY) / FMath::Max(S, 0.001f);

	auto HitItem = [&](float X, float Y, float W, float H) -> bool
	{
		return DX >= X && DX <= X + W && DY >= Y && DY <= Y + H;
	};

	if (Phase == EQZPhase::Menu)
	{
		const bool bUp = PC->WasInputKeyJustPressed(EKeys::Up) || PC->WasInputKeyJustPressed(EKeys::W);
		const bool bDownKey = PC->WasInputKeyJustPressed(EKeys::Down) || PC->WasInputKeyJustPressed(EKeys::S);
		if (bUp || bDownKey)
		{
			Selected = (Selected == 0) ? 1 : 0;
			PlayUi(SndHover, 0.8f);
		}
		if (HitItem(120.f, 600.f, 520.f, 82.f) || HitItem(120.f, 690.f, 520.f, 82.f))
		{
			int32 Hover = HitItem(120.f, 600.f, 520.f, 82.f) ? 0 : 1;
			if (Hover != Selected) { Selected = Hover; PlayUi(SndHover, 0.8f); }
		}
		const bool bConfirm = PC->WasInputKeyJustPressed(EKeys::Enter) || PC->WasInputKeyJustPressed(EKeys::SpaceBar) ||
			(bClickUp && (HitItem(120.f, 600.f, 520.f, 82.f) || HitItem(120.f, 690.f, 520.f, 82.f)));
		if (bConfirm)
		{
			if (Selected == 0) StartGame();
			else UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
		}
		return;
	}

	if (Phase == EQZPhase::Intro)
	{
		PhaseTime = (float)(RealNow - IntroStartAt);
		if (PhaseTime >= 2.4f)
		{
			Phase = EQZPhase::Playing;
			PlayStartAt = RealNow;
			PlayElapsed = 0.f;
			bRevealPending = true;
			RevealStartAt = RealNow;
			RevealMontageSeenAt = -1.0;
			bInputUnlocked = false;
			bHideDuringUi = false;
			HidePlayerModels(false);
			GuardHelperShapes(true);
			// Resume the world: the template's own queued equip/unholster montage now plays
			// naturally, once, with the correct first-person weapon pose.
			HoldMenuWorld(false);
		}
		return;
	}

	if (Phase == EQZPhase::Playing && bPaused)
	{
		const bool bUp = PC->WasInputKeyJustPressed(EKeys::Up) || PC->WasInputKeyJustPressed(EKeys::W);
		const bool bDownKey = PC->WasInputKeyJustPressed(EKeys::Down) || PC->WasInputKeyJustPressed(EKeys::S);
		if (bUp) { Selected = (Selected + 2) % 3; PlayUi(SndHover, 0.8f); }
		if (bDownKey) { Selected = (Selected + 1) % 3; PlayUi(SndHover, 0.8f); }
		bool bHover = false;
		for (int32 i = 0; i < 3; ++i)
		{
			if (HitItem(120.f, 590.f + i * 90.f, 520.f, 82.f))
			{
				if (Selected != i) { Selected = i; PlayUi(SndHover, 0.8f); }
				bHover = true;
			}
		}
		if (bEscPressed)
		{
			ResumeGame();
			return;
		}
		const bool bConfirm = PC->WasInputKeyJustPressed(EKeys::Enter) || (bClickUp && bHover);
		if (bConfirm)
		{
			if (Selected == 0) ResumeGame();
			else if (Selected == 1) { PlayUi(SndClick, 1.f); ReloadLevel(); }
			else { PlayUi(SndBack, 1.f); UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false); }
		}
		return;
	}

	if (Phase == EQZPhase::Playing)
	{
		if (bRevealPending)
		{
			TickReveal();
			PlayElapsed = 0.f;
			return;
		}
		if (!bInputUnlocked)
		{
			bInputUnlocked = true;
			EnablePawnInput();
			SetMouseMode(false, false);
			bIgnoreClick = true;
			PlayStartAt = RealNow;
		}
		else if (bEscPressed)
		{
			EnterPause();
			return;
		}

		const float HP = GetHealth();
		if (HP <= 0.01f)
		{
			EnterDead();
			return;
		}
		PlayElapsed = (float)(RealNow - PlayStartAt);
		ZombieRefresh -= RealDt;
		if (ZombieRefresh <= 0.f)
		{
			ZombieRefresh = 0.1f;
			RefreshZombieCount();
		}
		if (bInputUnlocked && AliveZombies <= 0 && TotalZombies > 0)
		{
			EnterVictory();
		}
		return;
	}

	if (Phase == EQZPhase::Dead)
	{
		const float HP = GetHealth();
		if (!bDebugDeathHold && HP > 0.01f)
		{
			Phase = EQZPhase::Playing;
			bRevealPending = false;
			bInputUnlocked = true;
			if (UWorld* W = GetWorld()) UGameplayStatics::SetGlobalTimeDilation(W, 1.f);
			EnablePawnInput();
			SetMouseMode(false, false);
			bIgnoreClick = true;
			// Second life: the template respawned us (new pawn / new weapon actors). Re-arm the helper-shape guard
			// immediately so nothing new (e.g. the muzzle collision sphere) can ever be drawn.
			GuardHelperShapes(true);
			return;
		}
		if (!bDebugDeathHold && RealNow - DeathShownAt > 4.6 && GetLives() <= 0)
		{
			ReloadLevel();
		}
		return;
	}

	if (Phase == EQZPhase::Victory)
	{
		const float VAge = (float)(RealNow - VictoryShownAt);
		// Confirm input is only accepted once the results screen has been readable for 0.5 s, so a click that was
		// already underway (or a double-click) can never skip the results the instant they appear. 8 s auto-return
		// is unchanged.
		const bool bConfirm = VAge >= 0.5f && (PC->WasInputKeyJustPressed(EKeys::SpaceBar) || bClickUp);
		if (bConfirm || VAge >= 8.0f)
		{
			ReloadLevel();
		}
		return;
	}
}

FString AQZObjectiveHUD::FormatTime(float Seconds) const
{
	const int32 T = FMath::Max(0, FMath::FloorToInt(Seconds));
	return FString::Printf(TEXT("%d 分 %d 秒"), T / 60, T % 60);
}

void AQZObjectiveHUD::DrawHUD()
{
	Super::DrawHUD();
	++DrawHudCalls;
	LastDrawnPhase = (int32)Phase;
	if (!Canvas) return;
	S = FMath::Min(Canvas->SizeX / 1920.f, Canvas->SizeY / 1080.f);
	OX = (Canvas->SizeX - 1920.f * S) * 0.5f;
	OY = (Canvas->SizeY - 1080.f * S) * 0.5f;
	{
		static double LastCanvasDbg = 0.0;
		if (RealNow - LastCanvasDbg > 1.0)
		{
			LastCanvasDbg = RealNow;
			UE_LOG(LogTemp, Display, TEXT("QZDBG canvas=%.0fx%.0f S=%.3f OX=%.1f OY=%.1f phase=%d"), (float)Canvas->SizeX, (float)Canvas->SizeY, S, OX, OY, (int32)Phase);
		}
	}

	// Make sure the game-flow layer starts even if BeginPlay ran before pawn spawn.
	if (Phase == EQZPhase::Menu && !MenuMusicComp && !bPaused)
	{
		// first frame of menu: initial input setup (cheap, idempotent)
		DisablePawnInput();
	}

	switch (Phase)
	{
	case EQZPhase::Menu: DrawMenu(); break;
	case EQZPhase::Intro: DrawIntro(); break;
	case EQZPhase::Playing: if (bPaused) DrawPause(); else DrawGameHud(); break;
	case EQZPhase::Dead: DrawGameHud(); DrawDeath(); break;
	case EQZPhase::Victory: DrawVictory(); break;
	}
}

void AQZObjectiveHUD::QZRect(float X, float Y, float W, float H, const FLinearColor& C)
{
	DrawRect(C, OX + X * S, OY + Y * S, W * S, H * S);
}

void AQZObjectiveHUD::QZText(const FString& Text, UFont* Font, float X, float Y, float Height, const FLinearColor& C, float AlignX)
{
	if (!Font || Text.IsEmpty()) return;
	float TW = 0.f, TH = 0.f;
	GetTextSize(Text, TW, TH, Font, 1.f);
	if (TH <= 0.f) TH = 24.f;
	const float Sc = (Height * S) / TH;
	const float PX = OX + X * S - TW * Sc * AlignX;
	DrawText(Text, C, PX, OY + Y * S, Font, Sc);
}

void AQZObjectiveHUD::QZTextW(const FString& Text, UFont* Font, float X, float Y, float Width, float Height, const FLinearColor& C)
{
	if (!Font || Text.IsEmpty()) return;
	float TW = 0.f, TH = 0.f;
	GetTextSize(Text, TW, TH, Font, 1.f);
	if (TH <= 0.f) TH = 24.f;
	float Sc = (Height * S) / TH;
	if (TW * Sc > Width * S && TW > 0.f) Sc = (Width * S) / TW;
	DrawText(Text, C, OX + X * S, OY + Y * S, Font, Sc);
}

void AQZObjectiveHUD::DrawBackdropTexture(UTexture2D* Tex, const FLinearColor& Tint)
{
	if (!Tex) return;
	DrawTexture(Tex, 0.f, 0.f, Canvas->SizeX, Canvas->SizeY, 0.f, 0.f, 1.f, 1.f, Tint, BLEND_Translucent);
}

void AQZObjectiveHUD::QZFullTex(UTexture2D* Tex, const FLinearColor& Tint)
{
	if (!Tex) return;
	DrawTexture(Tex, 0.f, 0.f, Canvas->SizeX, Canvas->SizeY, 0.f, 0.f, 1.f, 1.f, Tint, BLEND_Opaque);
}

void AQZObjectiveHUD::DrawDimmer(float Alpha)
{
	QZRect(0.f, 0.f, 1920.f, 1080.f, FLinearColor(0.f, 0.f, 0.f, Alpha));
}

bool AQZObjectiveHUD::MouseIn(float X, float Y, float W, float H, float& OutMX, float& OutMY) const
{
	APlayerController* PC = GetOwningPlayerController();
	if (!PC) return false;
	float MX = 0.f, MY = 0.f;
	if (!PC->GetMousePosition(MX, MY)) return false;
	OutMX = (MX - OX) / FMath::Max(S, 0.001f);
	OutMY = (MY - OY) / FMath::Max(S, 0.001f);
	return OutMX >= X && OutMX <= X + W && OutMY >= Y && OutMY <= Y + H;
}

void AQZObjectiveHUD::DrawMenu()
{
	if (TexKeyArt) QZFullTex(TexKeyArt);
	else { QZRect(0.f, 0.f, 1920.f, 1080.f, FLinearColor(0.02f, 0.015f, 0.015f, 1.f)); }
	// darken the key art to match the old menu's moody, low-key exposure
	QZRect(0.f, 0.f, 1920.f, 1080.f, FLinearColor(0.f, 0.f, 0.f, 0.52f));
	QZRect(0.f, 0.f, 760.f, 1080.f, FLinearColor(0.f, 0.f, 0.f, 0.22f));

	// top right hazard stripes
	for (int32 i = 0; i < 10; ++i)
	{
		QZRect(1236.f + i * 68.f, 178.f, 40.f, 16.f, FLinearColor(0.72f, 0.12f, 0.10f, 0.78f));
	}

	// red vertical spine
	QZRect(120.f, 258.f, 4.f, 596.f, FLinearColor(0.78f, 0.14f, 0.11f, 0.95f));

	QZText(TEXT("QUARANTINE ZONE 13  //  HOSPITAL WING"), FontStaat, 172.f, 260.f, 27.f, QZRed);

	// title with a subtle drop shadow
	QZText(TEXT("隔离区13"), FontSerifHeavy, 172.f, 306.f, 168.f, FLinearColor(0.f, 0.f, 0.f, 0.55f));
	QZText(TEXT("隔离区13"), FontSerifHeavy, 168.f, 300.f, 168.f, QZCream);

	QZText(TEXT("住院部  ·  清理行动"), FontSerifBold, 172.f, 520.f, 44.f, FLinearColor(0.86f, 0.83f, 0.77f, 1.f));
	QZRect(172.f, 598.f, 420.f, 2.f, FLinearColor(0.80f, 0.13f, 0.11f, 0.9f));

	const TCHAR* Items[2] = { TEXT("开始行动"), TEXT("退出游戏") };
	for (int32 i = 0; i < 2; ++i)
	{
		const float Y = 620.f + i * 90.f;
		const bool bSel = (i == Selected);
		if (bSel)
		{
			QZRect(128.f, Y + 6.f, 5.f, 58.f, QZRed);
			QZRect(133.f, Y + 2.f, 390.f, 66.f, FLinearColor(0.75f, 0.10f, 0.08f, 0.22f));
		}
		QZText(Items[i], FontSerifBold, 182.f, Y, 58.f, bSel ? QZCream : FLinearColor(0.74f, 0.72f, 0.68f, 0.9f));
	}

	QZText(TEXT("QUARANTINE PROTOCOL // 13"), FontStaat, 1840.f, 1014.f, 20.f, FLinearColor(0.72f, 0.24f, 0.20f, 0.85f), 1.f);
}

void AQZObjectiveHUD::DrawPause()
{
	DrawDimmer(0.55f);
	if (TexPauseOverlay) DrawBackdropTexture(TexPauseOverlay, FLinearColor(1.f, 1.f, 1.f, 0.9f));
	else DrawDimmer(0.25f);

	// UI_PauseOverlay already carries the spine, title, subtitle and red rule; only the
	// interactive items are drawn here so nothing is double-rendered.
	const TCHAR* Items[3] = { TEXT("继续行动"), TEXT("重新开始"), TEXT("退出游戏") };
	for (int32 i = 0; i < 3; ++i)
	{
		const float Y = 604.f + i * 90.f;
		const bool bSel = (i == Selected);
		if (bSel)
		{
			QZRect(128.f, Y + 6.f, 5.f, 56.f, QZRed);
			QZRect(133.f, Y + 2.f, 400.f, 64.f, FLinearColor(0.75f, 0.10f, 0.08f, 0.24f));
		}
		QZText(Items[i], FontSerifBold, 182.f, Y, 56.f, bSel ? QZCream : FLinearColor(0.74f, 0.72f, 0.68f, 0.9f));
	}
}

void AQZObjectiveHUD::DrawIntro()
{
	// short, cinematic mission brief: fade in 0.25s, hold, fade out 0.35s
	const float T = PhaseTime;
	float A = 1.f;
	if (T < 0.25f) A = T / 0.25f;
	else if (T > 2.05f) A = FMath::Clamp((2.4f - T) / 0.35f, 0.f, 1.f);
	LastIntroAlpha = A;

	QZRect(0.f, 0.f, 1920.f, 1080.f, FLinearColor(0.f, 0.f, 0.f, 0.90f * A));
	if (TexTitleOverlay) DrawBackdropTexture(TexTitleOverlay, FLinearColor(1.f, 1.f, 1.f, 1.0f * A));

	const FLinearColor C1(QZCream.R, QZCream.G, QZCream.B, A);
	const FLinearColor R1(QZRed.R, QZRed.G, QZRed.B, A);
	const FLinearColor G1(0.80f, 0.78f, 0.73f, A);

	QZText(TEXT("QUARANTINE ZONE 13  //  CONTAINMENT BREACH"), FontStaat, 960.f, 372.f, 27.f, R1, 0.5f);
	QZText(TEXT("隔离区13 · 住院部"), FontSerifHeavy, 960.f, 402.f, 110.f, C1, 0.5f);
	QZText(TEXT("目标：清理院内所有感染者"), FontSansRegular, 960.f, 554.f, 36.f, G1, 0.5f);
}

void AQZObjectiveHUD::DrawGameHud()
{
	// ---------- objective tracker (top-left; panel texture already carries icon + static title) ----------
	if (TexTrackerPanel)
	{
		DrawTexture(TexTrackerPanel, OX + 30.f * S, OY + 26.f * S, 600.f * S, 82.f * S, 0.f, 0.f, 1.f, 1.f, FLinearColor(1.f, 1.f, 1.f, 0.96f), BLEND_Translucent);
		QZText(FString::Printf(TEXT("剩余 %d / %d"), AliveZombies, TotalZombies), FontSansBold, 124.f, 79.f, 25.f, QZCream);
	}
	else
	{
		QZRect(30.f, 26.f, 600.f, 82.f, FLinearColor(0.f, 0.f, 0.f, 0.62f));
		QZRect(30.f, 26.f, 5.f, 82.f, QZRed);
		QZText(FString::Printf(TEXT("剩余感染者 %d / %d"), AliveZombies, TotalZombies), FontSansBold, 124.f, 52.f, 28.f, QZCream);
	}
}

void AQZObjectiveHUD::DrawDeath()
{
	const float A = FMath::Clamp((float)(RealNow - DeathShownAt) / 0.45f, 0.f, 1.f);
	DrawDimmer(0.62f * A);
	if (TexDeathOverlay) DrawBackdropTexture(TexDeathOverlay, FLinearColor(1.f, 1.f, 1.f, 1.0f * A));

	QZText(TEXT("SIGNAL LOST  //  SUBJECT DECEASED"), FontStaat, 960.f, 284.f, 30.f, FLinearColor(QZRed.R, QZRed.G, QZRed.B, A), 0.5f);
	QZText(TEXT("你已死亡"), FontSerifHeavy, 960.f, 322.f, 142.f, FLinearColor(0.92f, 0.87f, 0.83f, A), 0.5f);
	QZText(FString::Printf(TEXT("击杀 %d / %d  ·  用时 %s"), DeathKills, TotalZombies, *FormatTime(DeathElapsed)), FontSansBold, 960.f, 538.f, 38.f, FLinearColor(0.90f, 0.87f, 0.82f, A), 0.5f);
	const int32 Lives = FMath::Max(0, GetLives());
	const bool bFinal = (Lives <= 0);
	QZText(bFinal ? TEXT("隔离失败 · 即将重新开始…") : FString::Printf(TEXT("剩余生命 %d · 即将重新部署…"), Lives), FontSansRegular, 960.f, 616.f, 30.f, FLinearColor(0.72f, 0.70f, 0.66f, A), 0.5f);
}

void AQZObjectiveHUD::DrawVictory()
{
	const float A = FMath::Clamp((float)(RealNow - VictoryShownAt) / 0.6f, 0.f, 1.f);
	DrawDimmer(0.55f * A);
	if (TexVictoryOverlay) DrawBackdropTexture(TexVictoryOverlay, FLinearColor(1.f, 1.f, 1.f, 1.0f * A));
	else QZRect(0.f, 0.f, 1920.f, 1080.f, FLinearColor(0.01f, 0.05f, 0.055f, 0.86f * A));

	const FLinearColor Teal(QZTeal.R, QZTeal.G, QZTeal.B, A);
	const FLinearColor Cream(QZCream.R, QZCream.G, QZCream.B, A);

	QZText(TEXT("SECTOR CLEARED  //  QUARANTINE COMPLETE"), FontStaat, 960.f, 388.f, 30.f, Teal, 0.5f);
	QZText(TEXT("区域已肃清"), FontSerifHeavy, 960.f, 434.f, 150.f, Cream, 0.5f);
	QZText(FString::Printf(TEXT("行动成功  ·  击杀 %d / %d  ·  用时 %s"), Kills, TotalZombies, *FormatTime(PlayElapsed)), FontSansBold, 960.f, 620.f, 38.f, Cream, 0.5f);
	QZText(TEXT("按 [空格] / [左键] 立即重新开始  ·  8 秒后自动重新开始"), FontSansRegular, 960.f, 702.f, 28.f, FLinearColor(0.82f, 0.86f, 0.84f, A), 0.5f);
}
