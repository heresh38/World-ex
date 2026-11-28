#include "SOReload.h"

namespace
{
	const FName NGun(TEXT("gun"));
	const FName NMag(TEXT("mag"));
	const FName NSpare(TEXT("spare"));
	const FName NBio(TEXT("bio"));
	const FName NShell(TEXT("shell"));
	const FName NRound(TEXT("round"));
	const FName NLoader(TEXT("loader"));
	const FName NBolt(TEXT("bolt"));
	const FName NCharge(TEXT("charge"));
	const FName NChargeUp(TEXT("chargeUp"));
	const FName NSlide(TEXT("slide"));
	const FName NPump(TEXT("pump"));
	const FName NBoltRot(TEXT("boltRot"));
	const FName NCrane(TEXT("crane"));
	const FName NSpin(TEXT("spin"));
	const FName NHatch(TEXT("hatch"));
	const FName NHand(TEXT("hand"));
	const FName NShow(TEXT("show"));
	const FName NFore(TEXT("fore"));
	const FName NPouch(TEXT("pouch"));
	const FName NDrop(TEXT("drop"));
	const FName NSeat(TEXT("seat"));
	const FName NSfx(TEXT("sfx"));
	const FName NEject(TEXT("eject"));
	const FName NRelease(TEXT("release"));
	const FName NHusk(TEXT("husk"));
}

FSOKey::FSOKey(float InT, std::initializer_list<float> Values, ESOEase InEase, FName InAnchor)
	: T(InT)
	, Ease(InEase)
	, Anchor(InAnchor)
{
	int32 i = 0;
	for (float Value : Values)
	{
		if (i < 6)
		{
			V[i++] = Value;
		}
	}
}

float FSOReloadPlayer::Ease(ESOEase Mode, float X)
{
	X = FMath::Clamp(X, 0.0f, 1.0f);
	switch (Mode)
	{
	case ESOEase::Linear: return X;
	case ESOEase::Out: return 1.0f - FMath::Pow(1.0f - X, 3.0f);
	case ESOEase::In: return X * X * X;
	case ESOEase::Back:
	{
		const float C = 1.9f;
		return 1.0f + (C + 1.0f) * FMath::Pow(X - 1.0f, 3.0f) + C * FMath::Square(X - 1.0f);
	}
	default: return X * X * X * (X * (X * 6.0f - 15.0f) + 10.0f); // smootherstep
	}
}

void FSOReloadPlayer::SampleKeys(const TArray<FSOKey>& Keys, float T, int32 Count, float* Out)
{
	if (Keys.Num() == 0)
	{
		for (int32 i = 0; i < Count; ++i) { Out[i] = 0.0f; }
		return;
	}
	int32 K = 0;
	while (K < Keys.Num() - 1 && Keys[K + 1].T <= T) { ++K; }
	const FSOKey& A = Keys[K];
	const FSOKey& B = Keys[FMath::Min(K + 1, Keys.Num() - 1)];
	if (&A == &B || T <= A.T)
	{
		for (int32 i = 0; i < Count; ++i) { Out[i] = A.V[i]; }
		return;
	}
	const float F = FMath::Min(1.0f, (T - A.T) / FMath::Max(1e-6f, B.T - A.T));
	const float W = Ease(B.Ease, F);
	for (int32 i = 0; i < Count; ++i) { Out[i] = A.V[i] + (B.V[i] - A.V[i]) * W; }
}

void FSOReloadPlayer::Start(TArray<FSOReloadSegment>&& InSegments, int32 InLoopFrom, int32 InLoopTo)
{
	Segments = MoveTemp(InSegments);
	Index = 0;
	LoopFrom = InLoopFrom;
	LoopTo = InLoopTo;
	Local = 0.0f;
	Elapsed = 0.0f;
	Duration = SOReload::GetDuration(Segments);
	FiredEvents.Reset();
	CycleLocal = -1.0f;
	const int32 Segment = Pose.Segment;
	Pose.Reset();
	Pose.Segment = Segment + 1;
	if (Segments.Num() > 0)
	{
		Sample(Segments[0], 0.0f);
	}
}

void FSOReloadPlayer::Cancel()
{
	Segments.Reset();
	LoopFrom = LoopTo = -1;
	const int32 Segment = Pose.Segment;
	Pose.Reset();
	Pose.Segment = Segment + 1;
}

bool FSOReloadPlayer::Interrupt()
{
	if (!IsInterruptible())
	{
		return false;
	}
	// The round or shell in hand goes back to the pouch; the closing segment runs from its start.
	Duration = Elapsed + Segments.Last().Duration;
	Index = Segments.Num() - 1;
	Local = 0.0f;
	FiredEvents.Reset();
	Pose.bShell = false;
	Pose.bRound = false;
	++Pose.Segment;
	return true;
}

void FSOReloadPlayer::FireEvents(const FSOReloadSegment& Segment, float T, TArray<FSOReloadEvent>& OutEvents)
{
	for (int32 i = 0; i < Segment.Events.Num(); ++i)
	{
		const FSOReloadEvent& Event = Segment.Events[i];
		const int32 Id = Index * 1000 + i;
		if (Event.T > T || FiredEvents.Contains(Id))
		{
			continue;
		}
		FiredEvents.Add(Id);
		if (Event.Name == NDrop)
		{
			if (Event.Arg == NLoader)
			{
				Pose.bLoader = false;
			}
			else
			{
				Pose.bMagVisible = false;
			}
		}
		else if (Event.Name == NSpare)
		{
			Pose.bSpareVisible = true;
		}
		else if (Event.Name == NSeat)
		{
			if (Pose.bSpareVisible)
			{
				Pose.bSpareVisible = false;
				Pose.bMagVisible = true;
				Pose.bMagSeated = true;
				FMemory::Memzero(Pose.Mag, sizeof(Pose.Mag));
			}
		}
		else if (Event.Name == NShell)
		{
			Pose.bShell = Event.Count > 0;
		}
		else if (Event.Name == NRound)
		{
			Pose.bRound = Event.Count > 0;
		}
		else if (Event.Name == NEject)
		{
			Pose.bRounds = false;
		}
		else if (Event.Name == NLoader)
		{
			Pose.bLoader = true;
		}
		else if (Event.Name == NRelease)
		{
			Pose.bRounds = true;
		}
		else if (Event.Name == NHusk)
		{
			Pose.bBio = false;
		}
		else if (Event.Name == NBio)
		{
			Pose.bBio = true;
		}
		OutEvents.Add(Event);
	}
}

void FSOReloadPlayer::Sample(const FSOReloadSegment& Segment, float T)
{
	auto Six = [&](FName Name, float* Out) { if (const TArray<FSOKey>* Keys = Segment.Channels.Find(Name)) { SampleKeys(*Keys, T, 6, Out); } };
	auto One = [&](FName Name, float& Out) { if (const TArray<FSOKey>* Keys = Segment.Channels.Find(Name)) { SampleKeys(*Keys, T, 1, &Out); } };
	Six(NGun, Pose.Gun);
	if (!Pose.bMagSeated)
	{
		Six(NMag, Pose.Mag);
	}
	Six(NSpare, Pose.Spare);
	Six(NBio, Pose.Bio);
	Six(NShell, Pose.Shell);
	Six(NRound, Pose.Round);
	if (const TArray<FSOKey>* Keys = Segment.Channels.Find(NLoader)) { SampleKeys(*Keys, T, 4, Pose.Loader); }
	One(NBolt, Pose.Bolt);
	One(NCharge, Pose.Charge);
	One(NChargeUp, Pose.ChargeUp);
	One(NSlide, Pose.Slide);
	One(NPump, Pose.Pump);
	One(NBoltRot, Pose.BoltRot);
	One(NCrane, Pose.Crane);
	One(NSpin, Pose.Spin);
	One(NHatch, Pose.Hatch);
	if (const TArray<FSOKey>* Keys = Segment.Channels.Find(NHand); Keys && Keys->Num() > 0)
	{
		int32 K = 0;
		while (K < Keys->Num() - 1 && (*Keys)[K + 1].T <= T) { ++K; }
		const FSOKey& A = (*Keys)[K];
		const FSOKey& B = (*Keys)[FMath::Min(K + 1, Keys->Num() - 1)];
		const float F = (&A == &B || T <= A.T) ? 0.0f : FMath::Min(1.0f, (T - A.T) / FMath::Max(1e-6f, B.T - A.T));
		Pose.bHand = true;
		Pose.HandAnchorA = A.Anchor;
		Pose.HandAnchorB = B.Anchor;
		FMemory::Memcpy(Pose.HandA, A.V, sizeof(Pose.HandA));
		FMemory::Memcpy(Pose.HandB, B.V, sizeof(Pose.HandB));
		Pose.HandAlpha = Ease(B.Ease, F);
	}
	// (an inspect's look: the named show the gun is in, keyed like the hand)
	if (const TArray<FSOKey>* Keys = Segment.Channels.Find(NShow); Keys && Keys->Num() > 0)
	{
		int32 K = 0;
		while (K < Keys->Num() - 1 && (*Keys)[K + 1].T <= T) { ++K; }
		const FSOKey& A = (*Keys)[K];
		const FSOKey& B = (*Keys)[FMath::Min(K + 1, Keys->Num() - 1)];
		const float F = (&A == &B || T <= A.T) ? 0.0f : FMath::Min(1.0f, (T - A.T) / FMath::Max(1e-6f, B.T - A.T));
		Pose.bShow = true;
		Pose.ShowA = A.Anchor;
		Pose.ShowB = B.Anchor;
		Pose.ShowAlpha = Ease(B.Ease, F);
	}
	else
	{
		Pose.bShow = false;
	}
}

bool FSOReloadPlayer::PeekHand(float Seconds, FName& OutA, FName& OutB, float& OutAlpha) const
{
	int32 I = Index;
	float At = Local + FMath::Max(Seconds, 0.0f);
	while (I < Segments.Num() && At >= Segments[I].Duration)
	{
		At -= Segments[I].Duration;
		++I;
	}
	const TArray<FSOKey>* Keys = Segments.IsValidIndex(I) ? Segments[I].Channels.Find(NHand) : nullptr;
	if (!Keys || Keys->Num() == 0)
	{
		return false;
	}
	const float T = At / FMath::Max(Segments[I].Duration, 1e-4f);
	int32 K = 0;
	while (K < Keys->Num() - 1 && (*Keys)[K + 1].T <= T) { ++K; }
	const FSOKey& A = (*Keys)[K];
	const FSOKey& B = (*Keys)[FMath::Min(K + 1, Keys->Num() - 1)];
	const float F = (&A == &B || T <= A.T) ? 0.0f : FMath::Min(1.0f, (T - A.T) / FMath::Max(1e-6f, B.T - A.T));
	// ("cur": the place the segment before ends on, and so on back)
	auto Named = [&](FName Anchor)
	{
		static const FName NCur(TEXT("cur"));
		for (int32 J = I - 1; Anchor == NCur && J >= 0; --J)
		{
			if (const TArray<FSOKey>* Before = Segments[J].Channels.Find(NHand); Before && Before->Num() > 0)
			{
				Anchor = Before->Last().Anchor;
			}
		}
		return Anchor;
	};
	OutA = Named(A.Anchor);
	OutB = Named(B.Anchor);
	OutAlpha = Ease(B.Ease, F);
	return true;
}

void FSOReloadPlayer::NotifyShot(FName Archetype)
{
	KickTime = 0.0f;
	KickArch = Archetype;
	if (Segments.Num() == 0 && SOReload::BuildCycle(Archetype, Cycle, CycleDelay))
	{
		CycleLocal = 0.0f;
		CycleFired.Reset();
	}
}

void FSOReloadPlayer::Idle(float DeltaTime, TArray<FSOReloadEvent>& OutEvents)
{
	// Blowback: the slide / carrier snaps back and returns after a shot.
	const float K = KickTime;
	const float Env = K < 0.03f ? K / 0.03f : FMath::Max(0.0f, 1.0f - (K - 0.03f) / 0.07f);
	const int32 Segment = Pose.Segment;
	Pose.Reset();
	Pose.Segment = Segment;
	const FName Kick = SOReload::GetStyle(KickArch);
	if (Kick == TEXT("pistol"))
	{
		Pose.Slide = bSlideLock ? 0.045f : 0.045f * Env;
	}
	else if (Kick == TEXT("rifle") || Kick.IsNone())
	{
		Pose.Bolt = 0.06f * Env;
	}
	else if (Kick == TEXT("carbine") || Kick == TEXT("ksmg") || Kick == TEXT("dmr"))
	{
		Pose.Bolt = 0.04f * Env;
	}

	// Pump rack / bolt throw after the shot.
	if (CycleLocal < 0.0f)
	{
		return;
	}
	if (CycleDelay > 0.0f)
	{
		CycleDelay -= DeltaTime;
		return;
	}
	CycleLocal += DeltaTime;
	if (CycleLocal >= Cycle.Duration)
	{
		CycleLocal = -1.0f;
		++Pose.Segment;
		return;
	}
	const float T = CycleLocal / Cycle.Duration;
	for (int32 i = 0; i < Cycle.Events.Num(); ++i)
	{
		if (Cycle.Events[i].T <= T && !CycleFired.Contains(i))
		{
			CycleFired.Add(i);
			OutEvents.Add(Cycle.Events[i]);
		}
	}
	Sample(Cycle, T);
}

bool FSOReloadPlayer::Update(float DeltaTime, TArray<FSOReloadEvent>& OutEvents)
{
	KickTime += DeltaTime;
	if (Segments.Num() == 0)
	{
		Idle(DeltaTime, OutEvents);
		return false;
	}

	Elapsed += DeltaTime;
	Local += DeltaTime;
	while (Index < Segments.Num() && Local >= Segments[Index].Duration)
	{
		FireEvents(Segments[Index], 1.0001f, OutEvents);
		Sample(Segments[Index], 1.0f);
		Local -= Segments[Index].Duration;
		++Index;
		++Pose.Segment;
		FiredEvents.Reset();
	}
	if (Index >= Segments.Num())
	{
		Segments.Reset();
		LoopFrom = LoopTo = -1;
		const int32 Segment = Pose.Segment;
		Pose.Reset();
		Pose.Segment = Segment + 1;
		return true;
	}
	const FSOReloadSegment& Segment = Segments[Index];
	const float T = Local / FMath::Max(Segment.Duration, 1e-4f);
	FireEvents(Segment, T, OutEvents);
	Sample(Segment, T);
	return false;
}

// ---------------------------------------------------------------------------------------------
// Sequences: a port of reload.js (magReload, revolverReload, pumpReload, boltReload, bioReload, cycleSeq).

namespace SOReload
{
	/** Six numbers with the small edits reload.js does on its arrays. */
	struct F6
	{
		float V[6] = { 0, 0, 0, 0, 0, 0 };
		F6() = default;
		F6(std::initializer_list<float> L)
		{
			int32 i = 0;
			for (float X : L) { if (i < 6) { V[i++] = X; } }
		}
		F6 Add(int32 i, float D) const { F6 R = *this; R.V[i] += D; return R; }
		F6 Mul(int32 i, float K) const { F6 R = *this; R.V[i] *= K; return R; }
		F6 Scale(float K) const { F6 R = *this; for (float& X : R.V) { X *= K; } return R; }
	};

	static FSOKey K(float T, const F6& P, ESOEase Ease = ESOEase::Smoother)
	{
		return FSOKey(T, { P.V[0], P.V[1], P.V[2], P.V[3], P.V[4], P.V[5] }, Ease);
	}

	static FSOKey K1(float T, float V, ESOEase Ease = ESOEase::Smoother)
	{
		return FSOKey(T, { V }, Ease);
	}

	static FSOKey H(float T, const TCHAR* Anchor, const F6& P, ESOEase Ease = ESOEase::Smoother)
	{
		return FSOKey(T, { P.V[0], P.V[1], P.V[2], P.V[3], P.V[4], P.V[5] }, Ease, FName(Anchor));
	}

	static void Ev(FSOReloadSegment& S, float T, const TCHAR* Name, const TCHAR* Arg = nullptr, int32 Count = 0)
	{
		FSOReloadEvent E;
		E.T = T;
		E.Name = Name;
		E.Arg = Arg ? FName(Arg) : NAME_None;
		E.Count = Count;
		S.Events.Add(E);
	}

	static FSOReloadSegment Seg(float Duration)
	{
		FSOReloadSegment S;
		S.Duration = Duration;
		return S;
	}

	float GetDuration(const TArray<FSOReloadSegment>& Segments)
	{
		float Total = 0.0f;
		for (const FSOReloadSegment& Segment : Segments)
		{
			Total += Segment.Duration;
		}
		return Total;
	}

	static const F6 Zero;

	static F6 G2For(FName Arch)
	{
		if (Arch == TEXT("carbine") || Arch == TEXT("ksmg")) return F6{ -0.04f, 0.05f, 0.03f, 0.2f, 0.2f, -0.2f };
		if (Arch == TEXT("pistol")) return F6{ -0.06f, 0.05f, 0.05f, 0.3f, 0.1f, 0.2f };
		return F6{ -0.05f, 0.05f, 0.03f, 0.2f, 0.3f, -0.3f }; // rifle, dmr
	}

	/** reload.js magReload: per-gun mag out (rock, strip, drop-free), seat (hook + rock, push, slap, tap) and chambering. */
	static TArray<FSOReloadSegment> MagSegments(FName Arch, bool bEmpty)
	{
		const bool bRifle = Arch == TEXT("rifle"), bKsmg = Arch == TEXT("ksmg"), bDmr = Arch == TEXT("dmr");
		const bool bPistol = Arch == TEXT("pistol"), bCarbine = Arch == TEXT("carbine");
		const F6 Tilt = bCarbine ? F6{ -0.05f, 0.04f, 0.02f, 0.16f, 0.26f, -0.42f } : bDmr ? F6{ -0.05f, 0.02f, 0.05f, 0.26f, 0.3f, -0.5f }
			: bKsmg ? F6{ -0.06f, 0.05f, 0.02f, 0.12f, 0.36f, -0.62f } : bPistol ? F6{ -0.09f, 0.06f, 0.06f, 0.38f, 0.22f, -0.35f }
			: F6{ -0.04f, 0.03f, 0.03f, 0.22f, 0.32f, -0.55f };
		const F6 T2 = Tilt.Mul(5, 0.8f).Add(3, 0.06f);
		TArray<FSOReloadSegment> Segs;

		FSOReloadSegment Main = Seg(1.0f);
		TArray<FSOKey> Mag, Hand;
		float DropT;
		if (bRifle)
		{
			// (the old magazine is out by half way and the hand at the pouch by 0.62, where the fresh one is taken: it got
			// there at 0.7, eight hundredths after the fresh magazine had left, and the keys ran backward in time: the hand
			// leapt to two thirds of the way up to the gun in one frame)
			Mag = { K(0, Zero), K(0.23f, Zero), K(0.38f, { 0, -0.004f, 0.004f, -0.45f, 0, 0 }), K(0.5f, { 0, -0.07f, 0.02f, -0.6f, 0, 0.1f }) };
			Hand = { H(0, TEXT("fore"), Zero), H(0.2f, TEXT("mag"), { 0, -0.01f, -0.01f, -0.2f, 0, -0.3f }), H(0.5f, TEXT("mag"), { 0, -0.01f, -0.01f, -0.3f, 0, -0.3f }),
				H(0.62f, TEXT("pouch"), { 0.04f, 0.1f, 0.1f, 0.4f, 0.3f, -0.5f }) };
			DropT = 0.5f;
		}
		else if (bKsmg)
		{
			Mag = { K(0, Zero), K(0.22f, Zero), K(0.36f, { 0, -0.03f, 0.012f, -0.15f, 0, 0 }), K(0.48f, { 0, -0.09f, 0.05f, -0.35f, 0, 0 }) };
			Hand = { H(0, TEXT("fore"), Zero), H(0.18f, TEXT("mag"), { 0, -0.02f, 0.02f, -0.3f, 0, -0.2f }), H(0.48f, TEXT("mag"), { 0, -0.02f, 0.03f, -0.4f, 0, -0.2f }),
				H(0.62f, TEXT("pouch"), { 0.05f, 0.12f, 0.1f, 0.4f, 0.3f, -0.5f }) };
			DropT = 0.48f;
		}
		else
		{
			Mag = { K(0, Zero), K(0.2f, Zero), K(0.32f, { 0, -0.035f, 0, 0.04f, 0, 0 }, ESOEase::In) };
			Hand = bPistol
				? TArray<FSOKey>{ H(0, TEXT("fore"), Zero), H(0.2f, TEXT("fore"), { 0.02f, -0.04f, 0.02f, 0.2f, 0.1f, -0.2f }), H(0.42f, TEXT("pouch"), { 0.02f, 0.18f, 0.14f, 0.4f, 0.25f, -0.4f }) }
				: TArray<FSOKey>{ H(0, TEXT("fore"), Zero), H(0.2f, TEXT("fore"), { -0.01f, -0.06f, -0.04f, 0.25f, 0.1f, -0.2f }), H(0.42f, TEXT("pouch"), { 0.02f, 0.14f, 0.12f, 0.4f, 0.25f, -0.4f }) };
			DropT = 0.32f;
		}
		const F6 Pre = bRifle ? F6{ 0, -0.035f, 0.012f, -0.42f, 0, 0 } : bKsmg ? F6{ 0, -0.05f, 0.006f, -0.08f, 0, 0 } : F6{ 0, -0.05f, -0.002f, 0.06f, 0, 0 };
		const float SeatT = bDmr ? 0.9f : bPistol ? 0.86f : 0.88f;
		TArray<FSOKey> Spare = { K(0, { 0, -0.42f, -0.18f, 0.5f, 0.2f, 0.3f }), K(0.62f, { 0, -0.42f, -0.18f, 0.5f, 0.2f, 0.3f }), K(0.74f, Pre.Scale(1.7f)), K(0.8f, Pre) };
		if (bRifle)
		{
			Spare.Append({ K(0.86f, { 0, -0.004f, 0.003f, -0.32f, 0, 0 }), K(0.92f, Zero, ESOEase::Out) }); // hook the lip, rock back
		}
		else if (bDmr)
		{
			Spare.Append({ K(0.85f, { 0, -0.008f, 0, 0, 0, 0 }), K(0.9f, Zero, ESOEase::Out) }); // firm push
		}
		else
		{
			Spare.Add(K(SeatT, Zero, ESOEase::Out));
		}
		Hand.Append({ H(0.62f, TEXT("pouch"), { 0, 0, 0, 0.5f, 0.3f, -0.6f }), H(0.74f, TEXT("spare"), { 0, 0, 0, -0.25f, 0.05f, -0.25f }),
			H(0.84f, TEXT("spare"), { 0, 0, 0, -0.2f, 0, -0.2f }) });
		if (bDmr)
		{
			Hand.Append({ H(0.93f, TEXT("magbase"), { 0, -0.03f, 0, -0.1f, 0, -0.1f }), H(0.97f, TEXT("magbase"), { 0, -0.004f, 0, -0.1f, 0, -0.1f }, ESOEase::Out) }); // tap the base
		}
		else if (bCarbine || bPistol)
		{
			Hand.Append({ H(0.9f, TEXT("magbase"), { 0, -0.035f, 0, -0.1f, 0, -0.15f }), H(0.94f, TEXT("magbase"), { 0, -0.006f, 0, -0.1f, 0, -0.15f }, ESOEase::Out) }); // slap
		}
		else
		{
			Hand.Add(H(0.95f, TEXT("spare"), { 0, -0.006f, 0, -0.2f, 0, -0.2f }));
		}
		Hand.Add(H(1.0f, TEXT("spare"), { 0, -0.012f, 0, -0.2f, 0, -0.2f }));
		const float SlapT = bDmr ? 0.97f : (bCarbine || bPistol) ? 0.94f : SeatT;
		Main.Channels.Add(NGun, { K(0, Zero), K(0.22f, Tilt), K(0.4f, Tilt.Add(1, -0.01f)), K(0.5f, Tilt), K(0.7f, T2), K(0.84f, T2),
			K(SlapT, T2.Add(1, 0.012f).Add(3, 0.05f), ESOEase::Out), K(1.0f, T2) });
		Main.Channels.Add(NHand, Hand);
		Main.Channels.Add(NMag, Mag);
		Main.Channels.Add(NSpare, Spare);
		if (bEmpty && bPistol)
		{
			Main.Channels.Add(NSlide, { K1(0, 0.045f) }); // locked back on the empty mag
		}
		Ev(Main, 0.18f, TEXT("sfx"), TEXT("magrelease"));
		Ev(Main, DropT, TEXT("drop"));
		Ev(Main, (bRifle || bKsmg) ? 0.6f : 0.5f, TEXT("sfx"), TEXT("pouch"));
		Ev(Main, 0.62f, TEXT("spare"));
		Ev(Main, SeatT - 0.04f, TEXT("sfx"), TEXT("magin"));
		Ev(Main, SlapT, TEXT("seat"));
		Ev(Main, SlapT, TEXT("sfx"), bDmr ? TEXT("tap") : TEXT("slap"));
		if (bPistol || bCarbine)
		{
			Ev(Main, 0.36f, TEXT("sfx"), TEXT("magclatter"));
		}
		Segs.Add(Main);

		// empty: chamber a round (per-gun manual of arms)
		const F6 G2 = G2For(Arch);
		if (bEmpty)
		{
			FSOReloadSegment Rack = Seg(0.32f);
			const TCHAR* Part = bPistol ? TEXT("slide") : (bCarbine || bKsmg) ? TEXT("charge") : TEXT("bolt");
			const F6 Hk = bCarbine ? F6{ 0.0f, 0.02f, -0.02f, -0.6f, 0, -0.25f } : bDmr ? F6{ 0.004f, -0.032f, 0.0f, -0.35f, 0, 0.25f }
				: bKsmg ? F6{ 0.01f, 0.0f, 0.0f, -0.3f, 0, -0.5f } : bPistol ? F6{ 0, 0.015f, -0.06f, -0.5f, -0.2f, -0.35f } : F6{ 0.004f, -0.03f, -0.01f, -0.35f, 0, 0.25f };
			const float Travel = bCarbine ? 0.065f : bDmr ? 0.07f : bKsmg ? 0.08f : bPistol ? 0.045f : 0.095f;
			Rack.Channels.Add(NGun, { K(0, T2), K(0.35f, G2), K(0.62f, G2.Add(2, 0.015f)), K(0.76f, G2.Add(3, 0.04f), ESOEase::Out), K(1.0f, G2) });
			Rack.Channels.Add(NHand, { H(0, TEXT("cur"), { 0, 0, 0, 0.2f, 0, -0.2f }), H(0.4f, Part, Hk), H(0.62f, Part, Hk), H(0.72f, Part, Hk.Add(1, 0.02f).Add(2, -0.03f)),
				H(1.0f, TEXT("fore"), { 0.02f, 0.03f, 0.04f, 0.1f, 0, 0 }) });
			const TArray<FSOKey> Pull = { K1(0, 0), K1(0.42f, 0), K1(0.62f, Travel), K1(0.7f, Travel), K1(0.76f, 0, ESOEase::Out) };
			Rack.Channels.Add(FName(Part), Pull);
			if (bCarbine || bKsmg)
			{
				Rack.Channels.Add(NBolt, { K1(0, 0), K1(0.42f, 0), K1(0.62f, 0.05f), K1(0.7f, 0.05f), K1(0.76f, 0, ESOEase::Out) });
			}
			if (bKsmg)
			{
				Rack.Channels.Add(NChargeUp, { K1(0, 0), K1(0.62f, 0), K1(0.68f, 0.006f), K1(0.72f, 0.006f), K1(0.76f, 0, ESOEase::Out) });
			}
			if (bPistol)
			{
				Rack.Channels.Add(NSlide, { K1(0, 0.045f), K1(0.42f, 0.045f), K1(0.6f, 0.05f), K1(0.66f, 0, ESOEase::Out) }); // slingshot from slide lock
			}
			Ev(Rack, 0.6f, TEXT("sfx"), bPistol ? TEXT("slideback") : TEXT("rackback"));
			Ev(Rack, bPistol ? 0.66f : 0.76f, TEXT("sfx"), bPistol ? TEXT("slidefwd") : TEXT("rackfwd"));
			Segs.Add(Rack);
		}

		// back on the foregrip
		FSOReloadSegment Back = Seg(0.24f);
		Back.Channels.Add(NGun, { K(0, bEmpty ? G2 : T2), K(1.0f, Zero) });
		Back.Channels.Add(NHand, { H(0, TEXT("cur"), { 0, 0, 0, 0.2f, 0, -0.2f }), H(0.85f, TEXT("fore"), Zero), H(1.0f, TEXT("fore"), Zero) });
		Segs.Add(Back);
		return Segs;
	}

	static TArray<FSOReloadSegment> RevolverSegments()
	{
		const F6 G1{ -0.06f, 0.03f, 0.05f, 0.25f, 0.3f, -0.7f }, G2{ -0.08f, 0.12f, 0.03f, 1.05f, 0.3f, -0.35f }, G3{ -0.06f, 0.02f, 0.05f, 0.1f, 0.25f, -0.75f };
		FSOReloadSegment S = Seg(1.0f);
		S.Channels.Add(NGun, { K(0, Zero), K(0.12f, G1), K(0.24f, G1), K(0.32f, G2), K(0.4f, G2.Add(1, -0.02f)), K(0.46f, G2), K(0.56f, G3), K(0.82f, G3),
			K(0.87f, G3.Add(5, -0.15f), ESOEase::Out), K(1.0f, Zero) });
		S.Channels.Add(NHand, { H(0, TEXT("fore"), Zero), H(0.12f, TEXT("cyl"), { 0.01f, 0, 0, -0.2f, 0, -0.6f }), H(0.22f, TEXT("cyl"), { 0.01f, 0, 0, -0.2f, 0, -0.6f }),
			H(0.32f, TEXT("ejector"), { 0, 0, 0.01f, -0.2f, 0, -0.4f }), H(0.38f, TEXT("ejector"), { 0, 0, -0.012f, -0.2f, 0, -0.4f }),
			H(0.42f, TEXT("ejector"), { 0, 0, 0.01f, -0.2f, 0, -0.4f }), H(0.52f, TEXT("pouch"), { 0, 0.05f, 0.05f, 0.5f, 0.3f, -0.6f }),
			H(0.6f, TEXT("pouch"), { 0, 0, 0, 0.5f, 0.3f, -0.6f }), H(0.7f, TEXT("loader"), { 0, 0, 0, -0.2f, 0, -0.5f }), H(0.76f, TEXT("loader"), { 0, 0, 0, -0.2f, 0, -0.5f }),
			H(0.8f, TEXT("loader"), { 0.01f, 0, -0.02f, -0.2f, 0, -0.5f }), H(0.84f, TEXT("cyl"), { 0.03f, 0, -0.01f, -0.2f, 0, -0.6f }),
			H(0.88f, TEXT("cyl"), { -0.006f, 0, 0, -0.2f, 0, -0.6f }, ESOEase::Out), H(1.0f, TEXT("fore"), Zero) });
		S.Channels.Add(NCrane, { K1(0, 0), K1(0.16f, 0), K1(0.24f, -1.5f, ESOEase::Back), K1(0.84f, -1.5f), K1(0.89f, 0, ESOEase::Out) });
		S.Channels.Add(NSpin, { K1(0, 0), K1(0.24f, 0), K1(0.3f, 0.6f, ESOEase::Out), K1(0.84f, 0.6f), K1(1.0f, 0.6f + UE_TWO_PI / 3.0f * 4.0f, ESOEase::Out) });
		S.Channels.Add(NLoader, { FSOKey(0, { 0.03f, -0.2f, -0.3f, 0 }), FSOKey(0.6f, { 0.03f, -0.2f, -0.3f, 0 }), FSOKey(0.7f, { 0, 0, -0.05f, 0 }),
			FSOKey(0.74f, { 0, 0, -0.01f, 0 }), FSOKey(0.76f, { 0, 0, 0, 0.25f }), FSOKey(0.79f, { 0, 0, 0, 0.25f }), FSOKey(0.82f, { -0.03f, 0.02f, -0.12f, 0.25f }) });
		Ev(S, 0.1f, TEXT("sfx"), TEXT("latch"));
		Ev(S, 0.22f, TEXT("sfx"), TEXT("cylopen"));
		Ev(S, 0.37f, TEXT("eject"));
		Ev(S, 0.37f, TEXT("sfx"), TEXT("eject"));
		Ev(S, 0.5f, TEXT("sfx"), TEXT("pouch"));
		Ev(S, 0.6f, TEXT("loader"));
		Ev(S, 0.74f, TEXT("sfx"), TEXT("speedload"));
		Ev(S, 0.77f, TEXT("release"));
		Ev(S, 0.77f, TEXT("seat"));
		Ev(S, 0.8f, TEXT("drop"), TEXT("loader"));
		Ev(S, 0.88f, TEXT("sfx"), TEXT("cylclose"));
		return { S };
	}

	/** Pump: one shell at a time into the tube from the loading port; racks at the end if it was empty. */
	static TArray<FSOReloadSegment> PumpSegments(int32 N, bool bEmpty)
	{
		const F6 G{ -0.05f, 0.04f, 0.04f, 0.18f, 0.2f, -0.95f };
		TArray<FSOReloadSegment> Segs;
		FSOReloadSegment First = Seg(1.0f);
		First.Channels.Add(NGun, { K(0, Zero), K(1.0f, G) });
		First.Channels.Add(NHand, { H(0, TEXT("fore"), Zero), H(1.0f, TEXT("pouch"), { 0.02f, 0.1f, 0.12f, 0.5f, 0.3f, -0.6f }) });
		Ev(First, 0.6f, TEXT("sfx"), TEXT("pouch"));
		Segs.Add(First);
		for (int32 i = 0; i < N; ++i)
		{
			FSOReloadSegment S = Seg(1.0f);
			S.Channels.Add(NGun, { K(0, G), K(0.62f, G), K(0.72f, G.Add(1, 0.006f).Add(3, 0.03f), ESOEase::Out), K(1.0f, G) });
			S.Channels.Add(NShell, { K(0, { 0.02f, -0.3f, -0.15f, 0, 0, 0 }), K(0.35f, { 0.015f, -0.07f, 0.02f, -0.2f, 0, 0 }), K(0.55f, { 0, -0.012f, 0.065f, -0.08f, 0, 0 }),
				K(0.72f, { 0, 0.046f, 0.14f, 0, 0, 0 }, ESOEase::Out) });
			S.Channels.Add(NHand, { H(0, TEXT("pouch"), { 0, 0, 0, 0.5f, 0.3f, -0.6f }), H(0.1f, TEXT("shell"), { 0, 0, 0, -0.3f, 0, -0.5f }),
				H(0.55f, TEXT("shell"), { 0, 0, 0, -0.2f, 0, -0.5f }), H(0.66f, TEXT("free"), { 0, 0.01f, 0.12f, -0.2f, 0, -0.5f }),
				H(0.74f, TEXT("free"), { 0, 0.015f, 0.15f, -0.15f, 0, -0.5f }), H(1.0f, TEXT("pouch"), { 0.01f, 0.05f, 0.06f, 0.5f, 0.3f, -0.6f }) });
			Ev(S, 0.0f, TEXT("shell"), nullptr, 1);
			Ev(S, 0.6f, TEXT("sfx"), TEXT("shellin"));
			Ev(S, 0.72f, TEXT("shell"), nullptr, 0);
			Ev(S, 0.72f, TEXT("grant"), nullptr, 1);
			Segs.Add(S);
		}
		FSOReloadSegment End = Seg(bEmpty ? 1.6f : 0.9f);
		if (bEmpty)
		{
			End.Channels.Add(NGun, { K(0, G), K(0.5f, { -0.03f, 0.02f, 0.02f, 0.1f, 0.1f, -0.3f }), K(0.75f, { -0.03f, 0.015f, 0.0f, 0.14f, 0.1f, -0.2f }),
				K(0.92f, { -0.03f, 0.02f, 0.03f, 0.12f, 0.1f, -0.25f }), K(1.0f, Zero) });
			End.Channels.Add(NPump, { K1(0, 0), K1(0.6f, 0), K1(0.75f, 0.075f, ESOEase::Out), K1(0.92f, 0, ESOEase::Out) });
			Ev(End, 0.68f, TEXT("sfx"), TEXT("pumpback"));
			Ev(End, 0.88f, TEXT("sfx"), TEXT("pumpfwd"));
		}
		else
		{
			End.Channels.Add(NGun, { K(0, G), K(0.5f, { -0.03f, 0.02f, 0.02f, 0.1f, 0.1f, -0.3f }), K(1.0f, Zero) });
		}
		End.Channels.Add(NHand, { H(0, TEXT("cur"), { 0, 0, 0, 0.5f, 0.3f, -0.6f }), H(0.6f, TEXT("pump"), { 0, -0.02f, 0, 0, 0, 0 }), H(1.0f, TEXT("pump"), { 0, -0.02f, 0, 0, 0, 0 }) });
		Segs.Add(End);
		return Segs;
	}

	/** Bolt-action: roll the rifle to show the port, bolt up and back, thumb rounds in one by one, bolt forward and down. */
	static TArray<FSOReloadSegment> BoltSegments(int32 N)
	{
		const F6 G{ -0.07f, 0.09f, 0.06f, 0.2f, 0.22f, 0.6f };
		const F6 Knob{ 0, 0, 0, -0.45f, -0.2f, -0.5f };
		TArray<FSOReloadSegment> Segs;
		FSOReloadSegment Open = Seg(1.0f);
		Open.Channels.Add(NGun, { K(0, Zero), K(0.4f, G), K(1.0f, G) });
		Open.Channels.Add(NHand, { H(0, TEXT("fore"), Zero), H(0.35f, TEXT("bolt"), Knob), H(0.7f, TEXT("bolt"), Knob), H(1.0f, TEXT("pouch"), { -0.04f, 0.12f, 0.12f, 0.5f, 0.3f, -0.6f }) });
		Open.Channels.Add(NBoltRot, { K1(0, 0), K1(0.4f, 0), K1(0.52f, -1.05f, ESOEase::Out), K1(1.0f, -1.05f) });
		Open.Channels.Add(NBolt, { K1(0, 0), K1(0.52f, 0), K1(0.68f, 0.085f, ESOEase::Out), K1(1.0f, 0.085f) });
		Ev(Open, 0.5f, TEXT("sfx"), TEXT("boltup"));
		Ev(Open, 0.66f, TEXT("sfx"), TEXT("boltback"));
		Ev(Open, 0.9f, TEXT("sfx"), TEXT("pouch"));
		Segs.Add(Open);
		for (int32 i = 0; i < N; ++i)
		{
			FSOReloadSegment S = Seg(1.0f);
			S.Channels.Add(NGun, { K(0, G), K(0.6f, G), K(0.7f, G.Add(1, -0.005f), ESOEase::Out), K(1.0f, G) });
			S.Channels.Add(NBoltRot, { K1(0, -1.05f) });
			S.Channels.Add(NBolt, { K1(0, 0.085f) });
			S.Channels.Add(NRound, { K(0, { -0.15f, -0.15f, -0.2f, 0, 0, 0 }), K(0.35f, { -0.07f, 0.1f, -0.005f, 0, 0.2f, 0 }), K(0.55f, { -0.022f, 0.09f, 0, 0, 0, 0 }),
				K(0.7f, { -0.004f, 0.072f, 0.002f, 0, 0, 0 }, ESOEase::Out) });
			S.Channels.Add(NHand, { H(0, TEXT("pouch"), { 0, 0, 0, 0.5f, 0.3f, -0.6f }), H(0.12f, TEXT("round"), Knob), H(0.55f, TEXT("round"), Knob),
				H(0.7f, TEXT("round"), Knob.Add(1, -0.004f)), H(1.0f, TEXT("pouch"), { -0.03f, 0.1f, 0.1f, 0.5f, 0.3f, -0.6f }) });
			Ev(S, 0.0f, TEXT("round"), nullptr, 1);
			Ev(S, 0.66f, TEXT("sfx"), TEXT("roundin"));
			Ev(S, 0.7f, TEXT("round"), nullptr, 0);
			Ev(S, 0.7f, TEXT("grant"), nullptr, 1);
			Segs.Add(S);
		}
		FSOReloadSegment Close = Seg(1.15f);
		Close.Channels.Add(NGun, { K(0, G), K(0.55f, G), K(0.62f, G.Add(3, 0.03f), ESOEase::Out), K(1.0f, Zero) });
		Close.Channels.Add(NHand, { H(0, TEXT("cur"), { 0, 0, 0, 0.5f, 0.3f, -0.6f }), H(0.3f, TEXT("bolt"), Knob), H(0.65f, TEXT("bolt"), Knob), H(1.0f, TEXT("fore"), Zero) });
		Close.Channels.Add(NBolt, { K1(0, 0.085f), K1(0.32f, 0.085f), K1(0.46f, 0, ESOEase::Out) });
		Close.Channels.Add(NBoltRot, { K1(0, -1.05f), K1(0.48f, -1.05f), K1(0.6f, 0, ESOEase::Out) });
		Ev(Close, 0.44f, TEXT("sfx"), TEXT("boltfwd"));
		Ev(Close, 0.58f, TEXT("sfx"), TEXT("boltdown"));
		Segs.Add(Close);
		return Segs;
	}

	/** Living guns: the hatch peels open, the spent husk slops out, fresh biomass is pushed in, the hatch squelches shut. */
	static TArray<FSOReloadSegment> BioSegments(FName Arch)
	{
		const bool bBrood = Arch == TEXT("brood"), bBile = Arch == TEXT("bile");
		const float Open = bBrood ? 1.25f : bBile ? -1.35f : 1.45f;
		const F6 G = bBrood ? F6{ -0.07f, -0.1f, -0.03f, -0.42f, 0.3f, -0.2f } : F6{ -0.1f, 0.06f, 0.1f, 0.22f, 0.5f, -0.8f };
		const FVector Off = bBrood ? FVector(0, 0.2f, -0.16f) : FVector(0.16f, -0.1f, -0.12f);
		FSOReloadSegment S = Seg(1.0f);
		S.Channels.Add(NGun, { K(0, Zero), K(0.16f, G), K(0.26f, G.Add(1, 0.01f), ESOEase::Out), K(0.34f, G), K(0.84f, G), K(0.9f, G.Add(3, 0.05f), ESOEase::Out), K(1.0f, Zero) });
		S.Channels.Add(NHand, { H(0, TEXT("fore"), Zero), H(0.14f, TEXT("hatch"), { 0, 0.02f, 0, -0.2f, 0, -0.4f }), H(0.22f, TEXT("hatch"), { 0, 0.03f, 0, -0.2f, 0, -0.4f }),
			H(0.4f, TEXT("pouch"), { 0, 0.1f, 0.1f, 0.5f, 0.3f, -0.6f }), H(0.5f, TEXT("pouch"), { 0, 0, 0, 0.5f, 0.3f, -0.6f }),
			H(0.62f, TEXT("biomass"), { 0, -0.025f, 0, -0.3f, 0, -0.5f }), H(0.74f, TEXT("biomass"), { 0, -0.022f, 0, -0.3f, 0, -0.5f }),
			H(0.8f, TEXT("biomass"), { 0, -0.01f, 0, -0.3f, 0, -0.5f }), H(0.86f, TEXT("hatch"), { 0, 0.015f, 0, -0.2f, 0, -0.4f }),
			H(0.9f, TEXT("hatch"), { 0, 0.005f, 0, -0.2f, 0, -0.4f }, ESOEase::Out), H(1.0f, TEXT("fore"), Zero) });
		S.Channels.Add(NHatch, { K1(0, 0), K1(0.18f, 0), K1(0.26f, Open * 1.15f, ESOEase::Back), K1(0.32f, Open * 0.92f), K1(0.4f, Open), K1(0.8f, Open),
			K1(0.86f, Open * 0.2f, ESOEase::In), K1(0.9f, -Open * 0.06f, ESOEase::Out), K1(0.95f, 0) });
		const F6 Far{ (float)Off.X, (float)Off.Y, (float)Off.Z, 0.6f, 0.4f, 0 };
		S.Channels.Add(NBio, { K(0, Zero), K(0.3f, Zero), K(0.301f, Far, ESOEase::Linear), K(0.5f, Far),
			K(0.66f, { (float)Off.X * 0.25f, (float)Off.Y * 0.25f, (float)Off.Z * 0.25f, 0.2f, 0.1f, 0 }),
			K(0.76f, { (float)Off.X * 0.05f, (float)Off.Y * 0.05f, (float)Off.Z * 0.05f, 0, 0, 0 }), K(0.8f, Zero, ESOEase::Out) });
		Ev(S, 0.2f, TEXT("sfx"), TEXT("hatchopen"));
		Ev(S, 0.22f, TEXT("drip"), TEXT("hatch"));
		Ev(S, 0.3f, TEXT("husk"));
		Ev(S, 0.45f, TEXT("sfx"), TEXT("pouch"));
		Ev(S, 0.5f, TEXT("bio"));
		Ev(S, 0.76f, TEXT("sfx"), TEXT("bioin"));
		Ev(S, 0.8f, TEXT("seat"));
		Ev(S, 0.8f, TEXT("drip"), TEXT("biomass"));
		Ev(S, 0.88f, TEXT("sfx"), TEXT("hatchclose"));
		Ev(S, 0.9f, TEXT("glow"));
		Ev(S, 0.92f, TEXT("drip"), TEXT("hatch"));
		return { S };
	}

	/** Energy line: the cell swap (reload.js energy dip, held in the hands): the gun rolls its flank up, the off hand
	 *  pulls the spent cell from under the receiver, fetches a fresh one and pushes it home. */
	static TArray<FSOReloadSegment> EnergySegments()
	{
		FSOReloadSegment S = Seg(1.0f);
		const F6 Dip{ 0.01f, -0.05f, 0.01f, 0.16f, 0.06f, 0.55f };
		S.Channels.Add(NGun, { K(0, Zero), K(0.18f, Dip), K(0.8f, Dip), K(0.88f, Dip.Add(1, 0.008f), ESOEase::Out), K(1.0f, Zero) });
		S.Channels.Add(NHand, { H(0, TEXT("fore"), Zero), H(0.16f, TEXT("magbase"), { 0, -0.02f, 0, 0, 0, 0 }), H(0.26f, TEXT("magbase"), { 0, -0.03f, 0, 0, 0, 0 }),
			H(0.48f, TEXT("pouch"), { 0, 0, 0, 0.5f, 0.3f, -0.6f }), H(0.58f, TEXT("pouch"), { 0, 0, 0, 0.5f, 0.3f, -0.6f }),
			H(0.76f, TEXT("magbase"), { 0, -0.02f, 0, 0, 0, 0 }), H(0.86f, TEXT("magbase"), Zero, ESOEase::Out), H(1.0f, TEXT("fore"), Zero) });
		Ev(S, 0.22f, TEXT("sfx"), TEXT("cellout"));
		Ev(S, 0.62f, TEXT("sfx"), TEXT("cellin"));
		Ev(S, 0.98f, TEXT("seat"));
		return { S };
	}

	/** A light gun's battery (the cell, its part `mag`): the gun rolls its flank up, the hand takes the cell, its lock
	 *  releases with a hiss (it drops a finger's breadth), the hand draws it out and lets it fall, fetches a fresh one,
	 *  pushes it home and turns it to lock; the gun charges up. */
	static TArray<FSOReloadSegment> CellSegments()
	{
		const F6 Dip{ -0.04f, 0.03f, 0.03f, 0.22f, 0.32f, -0.55f };   // (the rifle's tilt: the cell's well turned to the eye)
		FSOReloadSegment Main = Seg(1.0f);
		Main.Channels.Add(NGun, { K(0, Zero), K(0.16f, Dip), K(0.2f, Dip.Add(1, 0.006f), ESOEase::Out), K(0.26f, Dip), K(0.78f, Dip),
			K(0.86f, Dip.Add(5, -0.06f), ESOEase::Out), K(0.9f, Dip.Add(1, 0.008f).Add(3, 0.03f), ESOEase::Out), K(1.0f, Dip) });
		Main.Channels.Add(NMag, { K(0, Zero), K(0.18f, Zero), K(0.21f, { 0, -0.018f, 0, 0, 0, 0 }, ESOEase::Out), K(0.3f, { 0, -0.018f, 0, 0, 0, 0 }),
			K(0.44f, { 0.01f, -0.13f, 0.02f, -0.25f, 0, 0.3f }) });
		Main.Channels.Add(NSpare, { K(0, { 0, -0.42f, -0.18f, 0.5f, 0.2f, 0.3f }), K(0.58f, { 0, -0.42f, -0.18f, 0.5f, 0.2f, 0.3f }),
			K(0.7f, { 0, -0.06f, 0.0f, 0.0f, 0.9f, 0 }), K(0.78f, { 0, 0, 0, 0, 0.9f, 0 }, ESOEase::Out), K(0.86f, Zero, ESOEase::Back) });
		Main.Channels.Add(NHand, { H(0, TEXT("fore"), Zero), H(0.15f, TEXT("mag"), { 0, -0.01f, 0, -0.2f, 0, -0.3f }), H(0.3f, TEXT("mag"), { 0, -0.01f, 0, -0.2f, 0, -0.3f }),
			H(0.44f, TEXT("mag"), { 0, -0.01f, 0, -0.3f, 0, -0.3f }), H(0.56f, TEXT("pouch"), { 0, 0, 0, 0.5f, 0.3f, -0.6f }),
			H(0.7f, TEXT("spare"), { 0, 0, 0, -0.25f, 0.05f, -0.25f }), H(0.78f, TEXT("spare"), { 0, 0, 0, -0.2f, 0, -0.2f }),
			H(0.86f, TEXT("spare"), { 0, 0, 0, -0.2f, -0.5f, -0.2f }, ESOEase::Back), H(1.0f, TEXT("spare"), { 0, 0, 0, -0.2f, -0.5f, -0.2f }) });
		Ev(Main, 0.19f, TEXT("sfx"), TEXT("cellpop"));
		Ev(Main, 0.19f, TEXT("fx"), TEXT("cellpop"), 120);
		Ev(Main, 0.32f, TEXT("sfx"), TEXT("cellout"));
		Ev(Main, 0.45f, TEXT("drop"));
		Ev(Main, 0.52f, TEXT("sfx"), TEXT("pouch"));
		Ev(Main, 0.6f, TEXT("spare"));
		Ev(Main, 0.77f, TEXT("sfx"), TEXT("cellin"));
		Ev(Main, 0.86f, TEXT("sfx"), TEXT("celllock"));
		Ev(Main, 0.87f, TEXT("seat"));
		Ev(Main, 0.88f, TEXT("fx"), TEXT("charge"), 110);
		Ev(Main, 0.88f, TEXT("sfx"), TEXT("charge"));
		FSOReloadSegment Back = Seg(0.22f);
		Back.Channels.Add(NGun, { K(0, Dip), K(1.0f, Zero) });
		Back.Channels.Add(NHand, { H(0, TEXT("cur"), { 0, 0, 0, 0.2f, 0, -0.2f }), H(0.85f, TEXT("fore"), Zero), H(1.0f, TEXT("fore"), Zero) });
		return { Main, Back };
	}

	/** A light gun's flank flap (the part `hatch`, on the side the player sees). Vent: the hand throws it open, the gun
	 *  purges its heat in a burst out of the opening and shudders with it, and the hand slaps it shut. Intake: the flap
	 *  swings open and the gun draws energy in from the air round it (motes of light streaming into the opening, a
	 *  rising hum), then it snaps shut and the gun charges up. */
	static TArray<FSOReloadSegment> FlapSegments(bool bVent)
	{
		const float Open = 1.1f;
		const F6 Show = bVent ? F6{ -0.02f, -0.03f, 0.02f, 0.12f, 0.1f, 0.42f } : F6{ -0.01f, 0.03f, 0.03f, 0.22f, 0.12f, 0.32f };
		FSOReloadSegment Main = Seg(1.0f);
		TArray<FSOKey> Gun = { K(0, Zero), K(0.14f, Show), K(0.24f, Show.Add(1, 0.008f), ESOEase::Out), K(0.28f, Show) };
		if (bVent)
		{
			// (the purge shoves the gun: a kick as it blows, a shudder while it runs)
			Gun.Append({ K(0.31f, Show.Add(3, -0.05f).Add(2, 0.01f), ESOEase::Out), K(0.38f, Show.Add(3, 0.012f)), K(0.46f, Show.Add(3, -0.015f)),
				K(0.54f, Show.Add(3, 0.01f)), K(0.62f, Show.Add(3, -0.008f)), K(0.7f, Show) });
		}
		else
		{
			// (it lifts a little as it fills, a tremble as the charge builds)
			Gun.Append({ K(0.45f, Show.Add(1, 0.006f)), K(0.6f, Show.Add(1, 0.01f).Add(5, 0.012f)), K(0.66f, Show.Add(1, 0.01f).Add(5, -0.012f)),
				K(0.72f, Show.Add(1, 0.01f)) });
		}
		Gun.Append({ K(0.8f, Show), K(0.86f, Show.Add(1, -0.01f).Add(3, -0.04f), ESOEase::Out), K(0.92f, Show.Add(3, 0.03f), ESOEase::Out), K(1.0f, Show) });
		Main.Channels.Add(NGun, Gun);
		Main.Channels.Add(NHatch, { K1(0, 0), K1(0.16f, 0), K1(0.24f, Open * 1.08f, ESOEase::Back), K1(0.28f, Open), K1(0.79f, Open), K1(0.85f, 0, ESOEase::In) });
		const F6 Hook{ 0, -0.012f, 0, -0.2f, 0, -0.4f };
		if (bVent)
		{
			Main.Channels.Add(NHand, { H(0, TEXT("fore"), Zero), H(0.13f, TEXT("hatch"), Hook), H(0.24f, TEXT("hatch"), Hook), H(0.34f, TEXT("fore"), Zero),
				H(0.72f, TEXT("fore"), Zero), H(0.8f, TEXT("hatch"), { 0, 0.02f, 0, -0.2f, 0, -0.4f }), H(0.85f, TEXT("hatch"), { 0, -0.004f, 0, -0.2f, 0, -0.4f }, ESOEase::In),
				H(1.0f, TEXT("hatch"), { 0, 0.01f, 0, -0.2f, 0, -0.4f }) });
		}
		else
		{
			// (the flap opens by itself; the hands stay on the gun and steady it: reaching for the flap, the arm crossed
			// the whole view)
			Main.Channels.Add(NHand, { H(0, TEXT("fore"), Zero), H(1.0f, TEXT("fore"), Zero) });
		}
		Ev(Main, 0.17f, TEXT("sfx"), TEXT("flapopen"));
		if (bVent)
		{
			Ev(Main, 0.27f, TEXT("sfx"), TEXT("vent"));
			Ev(Main, 0.27f, TEXT("fx"), TEXT("vent"), 470);
		}
		else
		{
			Ev(Main, 0.27f, TEXT("sfx"), TEXT("intake"));
			Ev(Main, 0.27f, TEXT("fx"), TEXT("intake"), 520);
		}
		Ev(Main, 0.82f, TEXT("seat"));
		Ev(Main, 0.85f, TEXT("sfx"), TEXT("flapclose"));
		Ev(Main, 0.86f, TEXT("fx"), TEXT("charge"), 110);
		Ev(Main, 0.86f, TEXT("sfx"), TEXT("charge"));
		FSOReloadSegment Back = Seg(0.22f);
		Back.Channels.Add(NGun, { K(0, Show), K(1.0f, Zero) });
		Back.Channels.Add(NHand, { H(0, TEXT("cur"), { 0, 0, 0, 0.2f, 0, -0.2f }), H(0.85f, TEXT("fore"), Zero), H(1.0f, TEXT("fore"), Zero) });
		return { Main, Back };
	}

	FName GetStyle(FName Arch)
	{
		// The light guns do not change magazines as the kinetic guns do (the owner, 2026-11-15: "a different reload than
		// the kinetic guns ... a part of the gun opens up and draws energy in from the air, some venting on overheating,
		// maybe a battery replacement"): "cell" (the battery: popped, pulled, a fresh one twisted home, the gun charges
		// up), "vent" (a flank flap thrown open, the heat purged in a burst, slapped shut) and "intake" (the flap opens
		// and the gun draws energy in from the air round it).
		static const TMap<FName, FName> Styles = { { TEXT("vr_rifle"), TEXT("carbine") }, { TEXT("vr_sniper"), TEXT("dmr") }, { TEXT("vr_smg"), TEXT("ksmg") },
			{ TEXT("vr_pistol"), TEXT("pistol") }, { TEXT("vr_shotgun"), TEXT("pump") }, { TEXT("vr_handcannon"), TEXT("revolver") },
			{ TEXT("auto"), TEXT("cell") }, { TEXT("smg"), TEXT("cell") }, { TEXT("pulse"), TEXT("cell") }, { TEXT("energy"), TEXT("cell") },
			{ TEXT("hmg"), TEXT("vent") }, { TEXT("sniper"), TEXT("vent") }, { TEXT("scout"), TEXT("vent") },
			{ TEXT("shotgun"), TEXT("intake") }, { TEXT("rocket"), TEXT("intake") }, { TEXT("handcannon"), TEXT("intake") }, { TEXT("sidearm"), TEXT("intake") },
			// the Sarketh's: a crystal cell changed by hand (their heat is vented by the gun itself, at full heat)
			{ TEXT("skr_rifle"), TEXT("cell") }, { TEXT("skr_rifle_v2"), TEXT("cell") }, { TEXT("skr_pistol"), TEXT("cell") }, { TEXT("skr_sniper"), TEXT("cell") }, { TEXT("skr_cannon"), TEXT("cell") }, { TEXT("skr_shotgun"), TEXT("cell") }, { TEXT("skr_handcannon"), TEXT("cell") } };
		const FName* Style = Styles.Find(Arch);
		return Style ? *Style : Arch;
	}

	/** Last Procession (belt-fed): the feed cover swings up on its front hinge, the spent box and its belt come away
	 *  downward, a fresh box is brought up and locked under the receiver, the cover is slapped shut; empty: the
	 *  charging handle on the right flank is racked. */
	static TArray<FSOReloadSegment> BeltSegments(bool bEmpty)
	{
		const float Open = 1.15f;
		const F6 Tilt{ -0.03f, 0.02f, 0.02f, 0.18f, 0.28f, -0.45f };
		const F6 T2 = Tilt.Mul(5, 0.8f).Add(3, 0.05f);
		TArray<FSOReloadSegment> Segs;
		FSOReloadSegment Main = Seg(1.0f);
		Main.Channels.Add(NGun, { K(0, Zero), K(0.12f, Tilt), K(0.2f, Tilt.Add(1, 0.008f), ESOEase::Out), K(0.28f, Tilt), K(0.4f, Tilt.Add(1, -0.012f)), K(0.5f, T2),
			K(0.76f, T2), K(0.8f, T2.Add(1, 0.014f), ESOEase::Out), K(0.9f, T2), K(0.93f, T2.Add(1, -0.012f).Add(3, 0.04f), ESOEase::Out), K(1.0f, T2) });
		Main.Channels.Add(NHatch, { K1(0, 0), K1(0.12f, 0), K1(0.2f, Open * 1.08f, ESOEase::Back), K1(0.26f, Open), K1(0.87f, Open), K1(0.92f, 0, ESOEase::In) });
		Main.Channels.Add(NMag, { K(0, Zero), K(0.3f, Zero), K(0.38f, { 0, -0.045f, 0, 0, 0, 0 }, ESOEase::In), K(0.46f, { 0.03f, -0.15f, 0, 0, 0, -0.3f }) });
		Main.Channels.Add(NSpare, { K(0, { 0.04f, -0.42f, -0.12f, 0.3f, 0, 0.3f }), K(0.58f, { 0.04f, -0.42f, -0.12f, 0.3f, 0, 0.3f }), K(0.7f, { 0, -0.09f, 0, 0, 0, 0.06f }),
			K(0.76f, { 0, -0.03f, 0, 0, 0, 0 }), K(0.8f, Zero, ESOEase::Out) });
		Main.Channels.Add(NHand, { H(0, TEXT("fore"), Zero), H(0.12f, TEXT("hatch"), { 0, 0.01f, 0, -0.2f, 0, -0.4f }), H(0.2f, TEXT("hatch"), { 0, 0.02f, 0, -0.2f, 0, -0.4f }),
			H(0.3f, TEXT("mag"), { 0, -0.02f, 0, -0.2f, 0, -0.3f }), H(0.46f, TEXT("mag"), { 0, -0.02f, 0, -0.3f, 0, -0.3f }),
			H(0.56f, TEXT("pouch"), { 0, 0, 0, 0.5f, 0.3f, -0.6f }), H(0.7f, TEXT("spare"), { 0, -0.02f, 0, -0.25f, 0.05f, -0.25f }),
			H(0.8f, TEXT("spare"), { 0, -0.02f, 0, -0.2f, 0, -0.2f }), H(0.88f, TEXT("hatch"), { 0, 0.03f, 0, -0.2f, 0, -0.4f }),
			H(0.93f, TEXT("hatch"), { 0, 0.005f, 0, -0.2f, 0, -0.4f }, ESOEase::Out), H(1.0f, TEXT("hatch"), { 0, 0.005f, 0, -0.2f, 0, -0.4f }) });
		Ev(Main, 0.14f, TEXT("sfx"), TEXT("hatchopen"));
		Ev(Main, 0.3f, TEXT("sfx"), TEXT("magrelease"));
		Ev(Main, 0.46f, TEXT("drop"));
		Ev(Main, 0.52f, TEXT("sfx"), TEXT("pouch"));
		Ev(Main, 0.58f, TEXT("spare"));
		Ev(Main, 0.77f, TEXT("sfx"), TEXT("magin"));
		Ev(Main, 0.8f, TEXT("seat"));
		Ev(Main, 0.8f, TEXT("sfx"), TEXT("slap"));
		Ev(Main, 0.92f, TEXT("sfx"), TEXT("hatchclose"));
		Segs.Add(Main);
		const F6 G2{ -0.05f, 0.05f, 0.03f, 0.2f, 0.3f, -0.3f };
		if (bEmpty)
		{
			FSOReloadSegment Rack = Seg(0.3f);
			const F6 Hk{ 0.004f, -0.03f, -0.01f, -0.35f, 0, 0.25f };
			Rack.Channels.Add(NGun, { K(0, T2), K(0.35f, G2), K(0.62f, G2.Add(2, 0.015f)), K(0.76f, G2.Add(3, 0.04f), ESOEase::Out), K(1.0f, G2) });
			Rack.Channels.Add(NHand, { H(0, TEXT("cur"), { 0, 0, 0, 0.2f, 0, -0.2f }), H(0.4f, TEXT("charge"), Hk), H(0.62f, TEXT("charge"), Hk),
				H(0.72f, TEXT("charge"), Hk.Add(1, 0.02f).Add(2, -0.03f)), H(1.0f, TEXT("fore"), { 0.02f, 0.03f, 0.04f, 0.1f, 0, 0 }) });
			Rack.Channels.Add(NCharge, { K1(0, 0), K1(0.42f, 0), K1(0.62f, 0.07f), K1(0.7f, 0.07f), K1(0.76f, 0, ESOEase::Out) });
			Ev(Rack, 0.6f, TEXT("sfx"), TEXT("rackback"));
			Ev(Rack, 0.76f, TEXT("sfx"), TEXT("rackfwd"));
			Segs.Add(Rack);
		}
		FSOReloadSegment Back = Seg(0.24f);
		Back.Channels.Add(NGun, { K(0, bEmpty ? G2 : T2), K(1.0f, Zero) });
		Back.Channels.Add(NHand, { H(0, TEXT("cur"), { 0, 0, 0, 0.2f, 0, -0.2f }), H(0.85f, TEXT("fore"), Zero), H(1.0f, TEXT("fore"), Zero) });
		Segs.Add(Back);
		return Segs;
	}

	/** Eulogy (fusion): the flank hatch flips up on its top hinge, the spent core crystal slides out of the jaws and
	 *  falls away, a fresh one is pushed home along the bore, the hatch snaps shut. */
	static TArray<FSOReloadSegment> CoreSegments()
	{
		const float Open = 1.4f;
		const F6 G{ -0.09f, 0.05f, 0.09f, 0.2f, 0.46f, -0.72f };
		const F6 Far{ 0.2f, -0.14f, -0.06f, 0.5f, 0.3f, 0 };
		FSOReloadSegment S = Seg(1.0f);
		S.Channels.Add(NGun, { K(0, Zero), K(0.16f, G), K(0.26f, G.Add(1, 0.01f), ESOEase::Out), K(0.34f, G), K(0.84f, G), K(0.9f, G.Add(3, 0.05f), ESOEase::Out), K(1.0f, Zero) });
		S.Channels.Add(NHand, { H(0, TEXT("fore"), Zero), H(0.14f, TEXT("hatch"), { 0, 0.02f, 0, -0.2f, 0, -0.4f }), H(0.22f, TEXT("hatch"), { 0, 0.03f, 0, -0.2f, 0, -0.4f }),
			H(0.3f, TEXT("biomass"), { 0.03f, -0.02f, 0, -0.3f, 0, -0.5f }), H(0.42f, TEXT("pouch"), { 0, 0.1f, 0.1f, 0.5f, 0.3f, -0.6f }),
			H(0.5f, TEXT("pouch"), { 0, 0, 0, 0.5f, 0.3f, -0.6f }), H(0.62f, TEXT("biomass"), { 0, -0.025f, 0, -0.3f, 0, -0.5f }),
			H(0.74f, TEXT("biomass"), { 0, -0.022f, 0, -0.3f, 0, -0.5f }), H(0.8f, TEXT("biomass"), { 0, -0.01f, 0, -0.3f, 0, -0.5f }),
			H(0.86f, TEXT("hatch"), { 0, 0.015f, 0, -0.2f, 0, -0.4f }), H(0.9f, TEXT("hatch"), { 0, 0.005f, 0, -0.2f, 0, -0.4f }, ESOEase::Out), H(1.0f, TEXT("fore"), Zero) });
		S.Channels.Add(NHatch, { K1(0, 0), K1(0.18f, 0), K1(0.25f, Open * 1.1f, ESOEase::Back), K1(0.31f, Open), K1(0.82f, Open), K1(0.87f, Open * 0.15f, ESOEase::In),
			K1(0.9f, 0, ESOEase::Out) });
		S.Channels.Add(NBio, { K(0, Zero), K(0.24f, Zero), K(0.3f, { 0.05f, -0.004f, 0, 0, 0, 0 }, ESOEase::In), K(0.301f, Far, ESOEase::Linear), K(0.5f, Far),
			K(0.66f, { 0.075f, 0.004f, 0, 0, 0.12f, 0 }), K(0.76f, { 0.02f, 0, 0, 0, 0, 0 }), K(0.8f, Zero, ESOEase::Out) });
		Ev(S, 0.2f, TEXT("sfx"), TEXT("hatchopen"));
		Ev(S, 0.28f, TEXT("sfx"), TEXT("cellout"));
		Ev(S, 0.3f, TEXT("husk"));
		Ev(S, 0.45f, TEXT("sfx"), TEXT("pouch"));
		Ev(S, 0.5f, TEXT("bio"));
		Ev(S, 0.76f, TEXT("sfx"), TEXT("bioin"));
		Ev(S, 0.8f, TEXT("seat"));
		Ev(S, 0.88f, TEXT("sfx"), TEXT("hatchclose"));
		return { S };
	}

	/** Funeral Bell (launcher): the tube comes down off the shoulder line, the breech lid on top swings open to the
	 *  right, a crystal warhead is lowered into the tube, the lid is pushed shut. */
	static TArray<FSOReloadSegment> BreechSegments()
	{
		const float Open = 1.5f;
		const F6 G{ 0.0f, -0.075f, 0.0f, 0.12f, 0.05f, 0.32f };
		const F6 Away{ 0.12f, -0.36f, -0.26f, 0.2f, 0, 0.3f };
		FSOReloadSegment S = Seg(1.0f);
		S.Channels.Add(NGun, { K(0, Zero), K(0.14f, G), K(0.24f, G.Add(1, 0.008f), ESOEase::Out), K(0.3f, G), K(0.76f, G), K(0.8f, G.Add(1, -0.012f), ESOEase::Out),
			K(0.86f, G), K(0.9f, G.Add(1, -0.01f).Add(3, 0.03f), ESOEase::Out), K(1.0f, Zero) });
		// the spent round is gone: what is left of it sits deep in the tube until the fresh one is seated
		S.Channels.Add(NMag, { K(0, Zero), K(0.1f, { 0, 0, 0.3f, 0, 0, 0 }) });
		S.Channels.Add(NHatch, { K1(0, 0), K1(0.14f, 0), K1(0.24f, Open * 1.06f, ESOEase::Back), K1(0.3f, Open), K1(0.84f, Open), K1(0.9f, 0, ESOEase::In) });
		S.Channels.Add(NSpare, { K(0, Away), K(0.5f, Away), K(0.64f, { 0.03f, 0.15f, 0, 0, 0, 0.1f }), K(0.72f, { 0, 0.1f, 0, 0, 0, 0 }), K(0.78f, Zero, ESOEase::In) });
		S.Channels.Add(NHand, { H(0, TEXT("fore"), Zero), H(0.13f, TEXT("hatch"), { 0.02f, 0.02f, 0, -0.2f, 0, -0.4f }), H(0.24f, TEXT("hatch"), { 0.02f, 0.02f, 0, -0.2f, 0, -0.4f }),
			H(0.42f, TEXT("pouch"), { 0, 0.1f, 0.1f, 0.5f, 0.3f, -0.6f }), H(0.5f, TEXT("pouch"), { 0, 0, 0, 0.5f, 0.3f, -0.6f }),
			H(0.64f, TEXT("spare"), { 0.02f, 0.03f, 0, -0.2f, 0, -0.3f }), H(0.78f, TEXT("spare"), { 0.02f, 0.03f, 0, -0.2f, 0, -0.3f }),
			H(0.85f, TEXT("hatch"), { 0.02f, 0.03f, 0, -0.2f, 0, -0.4f }), H(0.9f, TEXT("hatch"), { 0.02f, 0.01f, 0, -0.2f, 0, -0.4f }, ESOEase::Out), H(1.0f, TEXT("fore"), Zero) });
		Ev(S, 0.16f, TEXT("sfx"), TEXT("hatchopen"));
		Ev(S, 0.45f, TEXT("sfx"), TEXT("pouch"));
		Ev(S, 0.5f, TEXT("spare"));
		Ev(S, 0.76f, TEXT("sfx"), TEXT("magin"));
		Ev(S, 0.78f, TEXT("seat"));
		Ev(S, 0.9f, TEXT("sfx"), TEXT("hatchclose"));
		return { S };
	}

	TArray<FSOReloadSegment> BuildReload(FName Arch, bool bEnergy, bool bHorror, bool bEmpty, float ReloadTime, int32 Rounds, int32& OutLoopFrom, int32& OutLoopTo)
	{
		OutLoopFrom = OutLoopTo = -1;
		TArray<FSOReloadSegment> Segs;
		const FName Own = Arch;
		Arch = GetStyle(Arch);
		const bool bLoop = Arch == TEXT("pump") || Arch == TEXT("bolt");
		if (bLoop)
		{
			const int32 N = FMath::Max(1, Rounds);
			Segs = Arch == TEXT("pump") ? PumpSegments(N, bEmpty) : BoltSegments(N);
			OutLoopFrom = 1;
			OutLoopTo = N;
			// per-round guns: ReloadTime is spread over nominal units (pump 2.8 s ~ 0.39 s a shell)
			const float Per = ReloadTime / (Arch == TEXT("pump") ? 7.2f : 6.5f);
			for (FSOReloadSegment& S : Segs)
			{
				S.Duration *= Per;
			}
			return Segs;
		}
		if (Arch == TEXT("rifle") || Arch == TEXT("carbine") || Arch == TEXT("dmr") || Arch == TEXT("ksmg") || Arch == TEXT("pistol"))
		{
			Segs = MagSegments(Arch, bEmpty);
		}
		else if (Arch == TEXT("cell"))
		{
			Segs = CellSegments();
		}
		else if (Arch == TEXT("vent") || Arch == TEXT("intake"))
		{
			Segs = FlapSegments(Arch == TEXT("vent"));
		}
		else if (Arch == TEXT("revolver"))
		{
			Segs = RevolverSegments();
		}
		else if (Own == TEXT("vr_lmg"))
		{
			Segs = BeltSegments(bEmpty);
		}
		else if (Own == TEXT("vr_fusion"))
		{
			Segs = CoreSegments();
		}
		else if (Own == TEXT("vr_rocket"))
		{
			Segs = BreechSegments();
		}
		else if (bHorror)
		{
			Segs = BioSegments(Arch);
		}
		else
		{
			Segs = EnergySegments();
		}
		// tactical = the weapon's reload time; an empty reload adds the chambering
		const float Nominal = Segs.Num() > 1 ? Segs[0].Duration + Segs.Last().Duration : Segs[0].Duration;
		const float Scale = ReloadTime / FMath::Max(Nominal, 1e-3f);
		for (FSOReloadSegment& S : Segs)
		{
			S.Duration *= Scale;
			for (FSOReloadEvent& E : S.Events)
			{
				if (E.Name == TEXT("fx"))
				{
					E.Count = FMath::RoundToInt(E.Count * S.Duration);   // (written as thousandths of the segment: now ms)
				}
			}
		}
		return Segs;
	}

	TArray<FSOReloadSegment> BuildMagReload(FName Archetype, bool bEmpty, float ReloadTime)
	{
		int32 From, To;
		return BuildReload(Archetype.IsNone() ? FName(TEXT("rifle")) : Archetype, false, false, bEmpty, ReloadTime, 0, From, To);
	}

	bool BuildCycle(FName Arch, FSOReloadSegment& Out, float& OutDelay)
	{
		Out = FSOReloadSegment();
		Arch = GetStyle(Arch);
		if (Arch == TEXT("pump"))
		{
			Out.Duration = 0.62f;
			Out.Channels.Add(NPump, { K1(0, 0), K1(0.32f, 0), K1(0.55f, 0.075f, ESOEase::Out), K1(0.82f, 0, ESOEase::Out) });
			Out.Channels.Add(NGun, { K(0, Zero), K(0.32f, Zero), K(0.55f, { -0.01f, -0.01f, 0.025f, 0.02f, 0.04f, -0.12f }), K(0.82f, { 0, -0.005f, 0.01f, 0.03f, 0.02f, -0.06f }), K(1.0f, Zero) });
			Out.Channels.Add(NHand, { H(0, TEXT("pump"), { 0, -0.02f, 0, 0, 0, 0 }), H(1.0f, TEXT("pump"), { 0, -0.02f, 0, 0, 0, 0 }) });
			Ev(Out, 0.4f, TEXT("sfx"), TEXT("pumpback"));
			Ev(Out, 0.7f, TEXT("sfx"), TEXT("pumpfwd"));
			OutDelay = 0.22f;
			return true;
		}
		if (Arch == TEXT("bolt"))
		{
			const F6 Knob{ 0, 0, 0, -0.45f, -0.2f, -0.5f };
			Out.Duration = 1.05f;
			Out.Channels.Add(NGun, { K(0, Zero), K(0.2f, { -0.02f, 0.02f, 0.03f, 0.06f, 0.08f, 0.35f }), K(0.8f, { -0.02f, 0.02f, 0.03f, 0.06f, 0.08f, 0.35f }), K(1.0f, Zero) });
			Out.Channels.Add(NHand, { H(0, TEXT("fore"), Zero), H(0.3f, TEXT("bolt"), Knob), H(0.75f, TEXT("bolt"), Knob), H(1.0f, TEXT("fore"), Zero) });
			Out.Channels.Add(NBoltRot, { K1(0, 0), K1(0.32f, 0), K1(0.42f, -1.05f, ESOEase::Out), K1(0.66f, -1.05f), K1(0.74f, 0, ESOEase::Out) });
			Out.Channels.Add(NBolt, { K1(0, 0), K1(0.42f, 0), K1(0.52f, 0.085f, ESOEase::Out), K1(0.58f, 0.085f), K1(0.66f, 0, ESOEase::Out) });
			Ev(Out, 0.4f, TEXT("sfx"), TEXT("boltup"));
			Ev(Out, 0.5f, TEXT("sfx"), TEXT("boltback"));
			Ev(Out, 0.5f, TEXT("eject"));
			Ev(Out, 0.62f, TEXT("sfx"), TEXT("boltfwd"));
			Ev(Out, 0.72f, TEXT("sfx"), TEXT("boltdown"));
			OutDelay = 0.3f;
			return true;
		}
		return false;
	}

	// ---------------------------------------------------------------------------------------------
	// The inspect (SOReload.h BuildInspect): the gun shown, its manual of arms worked as a shooter checks a gun, shown
	// again from the other side, and back into the hands' hold. Nothing is loaded or spent.

	static FSOReloadSegment InspectCheck(FName Style, FName Own, bool bHorror, const F6& L, const F6& R, bool& bOutRight)
	{
		bOutRight = Style == TEXT("pistol") || Style == TEXT("rifle") || Style == TEXT("dmr") || Style == TEXT("carbine") || Style == TEXT("ksmg")
			|| Style == TEXT("pump") || Style == TEXT("bolt") || Own == TEXT("vr_lmg") || Own == TEXT("vr_rocket");
		const F6 B = bOutRight ? R : L;
		const F6 Hook{ 0, -0.012f, 0, -0.2f, 0, -0.4f };
		if (Style == TEXT("pistol"))
		{
			// a press check: the slide eased back a finger's breadth to show the round in the chamber, and let go
			FSOReloadSegment S = Seg(1.0f);
			const F6 Hk{ 0, 0.015f, -0.06f, -0.5f, -0.2f, -0.35f };
			S.Channels.Add(NGun, { K(0, B), K(0.3f, B.Add(4, 0.06f)), K(0.62f, B.Add(4, 0.08f).Add(5, -0.05f)), K(0.7f, B.Add(3, 0.03f).Add(4, 0.08f), ESOEase::Out),
				K(1.0f, B) });
			S.Channels.Add(NHand, { H(0, TEXT("fore"), Zero), H(0.26f, TEXT("slide"), Hk), H(0.64f, TEXT("slide"), Hk), H(0.74f, TEXT("slide"), Hk), H(1.0f, TEXT("fore"), Zero) });
			S.Channels.Add(NSlide, { K1(0, 0), K1(0.32f, 0), K1(0.46f, 0.02f), K1(0.62f, 0.02f), K1(0.69f, 0, ESOEase::Out) });
			Ev(S, 0.42f, TEXT("sfx"), TEXT("slideback"));
			Ev(S, 0.69f, TEXT("sfx"), TEXT("slidefwd"));
			return S;
		}
		if (Style == TEXT("rifle") || Style == TEXT("dmr") || Style == TEXT("carbine") || Style == TEXT("ksmg"))
		{
			// a chamber check (the handle drawn back a little and let ride home; a tap under the magazine after it bent the
			// support wrist 84 degrees as the hand went from the handle to the magazine's base)
			const bool bCharge = Style == TEXT("carbine") || Style == TEXT("ksmg");
			const TCHAR* Part = bCharge ? TEXT("charge") : TEXT("bolt");
			const F6 Hk{ 0.004f, -0.03f, -0.01f, -0.35f, 0, 0.25f };
			FSOReloadSegment S = Seg(1.25f);
			S.Channels.Add(NGun, { K(0, B), K(0.2f, B.Add(5, 0.08f)), K(0.5f, B.Add(5, 0.1f)), K(0.56f, B.Add(5, 0.1f).Add(3, 0.025f), ESOEase::Out),
				K(0.66f, B.Add(5, 0.06f)), K(0.8f, B.Add(1, 0.01f), ESOEase::Out), K(1.0f, B) });
			S.Channels.Add(NHand, { H(0, TEXT("fore"), Zero), H(0.2f, Part, Hk), H(0.5f, Part, Hk), H(0.56f, Part, Hk), H(0.84f, TEXT("fore"), Zero),
				H(1.0f, TEXT("fore"), Zero) });
			const TArray<FSOKey> Draw = { K1(0, 0), K1(0.24f, 0), K1(0.36f, 0.028f), K1(0.5f, 0.028f), K1(0.56f, 0, ESOEase::Out) };
			S.Channels.Add(FName(Part), Draw);
			if (bCharge)
			{
				S.Channels.Add(NBolt, { K1(0, 0), K1(0.24f, 0), K1(0.36f, 0.022f), K1(0.5f, 0.022f), K1(0.56f, 0, ESOEase::Out) });
			}
			Ev(S, 0.32f, TEXT("sfx"), TEXT("rackback"));
			Ev(S, 0.56f, TEXT("sfx"), TEXT("rackfwd"));
			return S;
		}
		if (Style == TEXT("pump"))
		{
			// the fore end eased back to show the shell in the chamber, and home again
			FSOReloadSegment S = Seg(1.0f);
			S.Channels.Add(NGun, { K(0, B), K(0.3f, B.Add(5, 0.06f)), K(0.66f, B.Add(5, 0.06f)), K(0.72f, B.Add(3, 0.025f).Add(5, 0.06f), ESOEase::Out), K(1.0f, B) });
			S.Channels.Add(NHand, { H(0, TEXT("fore"), Zero), H(0.2f, TEXT("pump"), { 0, -0.02f, 0, 0, 0, 0 }), H(0.8f, TEXT("pump"), { 0, -0.02f, 0, 0, 0, 0 }),
				H(1.0f, TEXT("fore"), Zero) });
			S.Channels.Add(NPump, { K1(0, 0), K1(0.25f, 0), K1(0.42f, 0.03f, ESOEase::Out), K1(0.62f, 0.03f), K1(0.72f, 0, ESOEase::Out) });
			Ev(S, 0.36f, TEXT("sfx"), TEXT("pumpback"));
			Ev(S, 0.72f, TEXT("sfx"), TEXT("pumpfwd"));
			return S;
		}
		if (Style == TEXT("bolt"))
		{
			// the bolt lifted and drawn back a little to see the round, run home and turned down
			const F6 Knob{ 0, 0, 0, -0.45f, -0.2f, -0.5f };
			FSOReloadSegment S = Seg(1.4f);
			S.Channels.Add(NGun, { K(0, B), K(0.25f, B.Add(5, 0.08f)), K(0.7f, B.Add(5, 0.08f)), K(0.76f, B.Add(5, 0.08f).Add(3, 0.02f), ESOEase::Out), K(1.0f, B) });
			S.Channels.Add(NHand, { H(0, TEXT("fore"), Zero), H(0.2f, TEXT("bolt"), Knob), H(0.78f, TEXT("bolt"), Knob), H(1.0f, TEXT("fore"), Zero) });
			S.Channels.Add(NBoltRot, { K1(0, 0), K1(0.24f, 0), K1(0.34f, -1.05f, ESOEase::Out), K1(0.66f, -1.05f), K1(0.76f, 0, ESOEase::Out) });
			S.Channels.Add(NBolt, { K1(0, 0), K1(0.34f, 0), K1(0.44f, 0.03f, ESOEase::Out), K1(0.56f, 0.03f), K1(0.64f, 0, ESOEase::Out) });
			Ev(S, 0.32f, TEXT("sfx"), TEXT("boltup"));
			Ev(S, 0.43f, TEXT("sfx"), TEXT("boltback"));
			Ev(S, 0.63f, TEXT("sfx"), TEXT("boltfwd"));
			Ev(S, 0.75f, TEXT("sfx"), TEXT("boltdown"));
			return S;
		}
		if (Style == TEXT("revolver"))
		{
			// the cylinder swung out, spun by the thumb and slowing, flicked home with the gun. The hand lets go as it
			// spins and goes back under the gun: kept on the cylinder until it was flicked home, it covered the gun's
			// whole left flank for most of the inspect (the pictures of 2026-11-28: a fist where the revolver should be)
			FSOReloadSegment S = Seg(1.6f);
			const F6 Cyl{ 0.01f, 0, 0, -0.2f, 0, -0.6f };
			S.Channels.Add(NGun, { K(0, B), K(0.14f, B.Add(5, -0.12f)), K(0.3f, B.Add(5, -0.16f)), K(0.8f, B.Add(5, -0.16f)),
				K(0.86f, B.Add(5, 0.22f).Add(3, 0.04f), ESOEase::Out), K(1.0f, B) });
			S.Channels.Add(NHand, { H(0, TEXT("fore"), Zero), H(0.12f, TEXT("cyl"), Cyl), H(0.3f, TEXT("cyl"), Cyl), H(0.36f, TEXT("cyl"), Cyl.Add(1, 0.012f).Add(0, 0.004f)),
				H(0.42f, TEXT("cyl"), Cyl), H(0.58f, TEXT("fore"), Zero), H(1.0f, TEXT("fore"), Zero) });
			S.Channels.Add(NCrane, { K1(0, 0), K1(0.12f, 0), K1(0.24f, -1.5f, ESOEase::Back), K1(0.82f, -1.5f), K1(0.88f, 0, ESOEase::Out) });
			S.Channels.Add(NSpin, { K1(0, 0), K1(0.34f, 0), K1(0.8f, 2.0f * UE_TWO_PI, ESOEase::Out) });
			Ev(S, 0.1f, TEXT("sfx"), TEXT("latch"));
			Ev(S, 0.22f, TEXT("sfx"), TEXT("cylopen"));
			Ev(S, 0.88f, TEXT("sfx"), TEXT("cylclose"));
			return S;
		}
		if (Style == TEXT("cell"))
		{
			// the cell's lock released with a hiss (it drops a finger's breadth), looked at, pushed home and turned to
			// lock; the gun charges up again
			FSOReloadSegment S = Seg(1.2f);
			const F6 Grip{ 0, -0.01f, 0, -0.2f, 0, -0.3f };
			S.Channels.Add(NGun, { K(0, B), K(0.28f, B.Add(5, -0.08f)), K(0.32f, B.Add(5, -0.08f).Add(1, 0.005f), ESOEase::Out), K(0.6f, B.Add(5, -0.08f)),
				K(0.74f, B.Add(5, -0.08f).Add(3, 0.02f), ESOEase::Out), K(1.0f, B) });
			S.Channels.Add(NHand, { H(0, TEXT("fore"), Zero), H(0.18f, TEXT("mag"), Grip), H(0.8f, TEXT("mag"), Grip), H(1.0f, TEXT("fore"), Zero) });
			S.Channels.Add(NMag, { K(0, Zero), K(0.26f, Zero), K(0.3f, { 0, -0.012f, 0, 0, 0, 0 }, ESOEase::Out), K(0.56f, { 0, -0.012f, 0, 0, 0, 0 }),
				K(0.62f, Zero, ESOEase::In), K(0.68f, { 0, 0, 0, 0, 0.5f, 0 }), K(0.76f, Zero, ESOEase::Back) });
			Ev(S, 0.28f, TEXT("sfx"), TEXT("cellpop"));
			Ev(S, 0.28f, TEXT("fx"), TEXT("cellpop"), 120);
			Ev(S, 0.62f, TEXT("sfx"), TEXT("cellin"));
			Ev(S, 0.75f, TEXT("sfx"), TEXT("celllock"));
			Ev(S, 0.76f, TEXT("fx"), TEXT("charge"), 110);
			Ev(S, 0.76f, TEXT("sfx"), TEXT("charge"));
			return S;
		}
		if (Style == TEXT("vent"))
		{
			// the flap thrown open on the light inside, a breath of heat let out, slapped shut (the hand goes to the flap in a
			// quarter of a second and comes back to it for the slap in a sixth: crossed in a tenth, the heavy machine gun's
			// support wrist bent past 80 on the way)
			const float Open = 1.1f * 0.6f;
			FSOReloadSegment S = Seg(1.15f);
			S.Channels.Add(NGun, { K(0, B), K(0.34f, B), K(0.38f, B.Add(3, -0.03f), ESOEase::Out), K(0.46f, B.Add(3, 0.008f)), K(0.54f, B), K(0.76f, B),
				K(0.8f, B.Add(3, 0.025f), ESOEase::Out), K(1.0f, B) });
			S.Channels.Add(NHand, { H(0, TEXT("fore"), Zero), H(0.2f, TEXT("hatch"), Hook), H(0.32f, TEXT("hatch"), Hook), H(0.44f, TEXT("fore"), Zero), H(0.6f, TEXT("fore"), Zero),
				H(0.74f, TEXT("hatch"), { 0, 0.02f, 0, -0.2f, 0, -0.4f }), H(0.79f, TEXT("hatch"), { 0, -0.004f, 0, -0.2f, 0, -0.4f }, ESOEase::In), H(1.0f, TEXT("fore"), Zero) });
			S.Channels.Add(NHatch, { K1(0, 0), K1(0.22f, 0), K1(0.32f, Open * 1.08f, ESOEase::Back), K1(0.36f, Open), K1(0.74f, Open), K1(0.79f, 0, ESOEase::In) });
			Ev(S, 0.24f, TEXT("sfx"), TEXT("flapopen"));
			Ev(S, 0.36f, TEXT("sfx"), TEXT("overheat"));
			Ev(S, 0.36f, TEXT("fx"), TEXT("overheat"), 400);
			Ev(S, 0.79f, TEXT("sfx"), TEXT("flapclose"));
			return S;
		}
		if (Style == TEXT("intake"))
		{
			// the flap opens by itself and the gun draws a little light in from the air; shut, it charges up (the hands
			// stay on the gun and steady it)
			const float Open = 1.1f * 0.7f;
			FSOReloadSegment S = Seg(1.3f);
			S.Channels.Add(NGun, { K(0, B), K(0.3f, B), K(0.5f, B.Add(1, 0.006f)), K(0.66f, B.Add(1, 0.008f).Add(5, 0.01f)), K(0.7f, B.Add(1, 0.008f).Add(5, -0.01f)),
				K(0.74f, B.Add(1, 0.006f)), K(0.8f, B.Add(3, 0.03f), ESOEase::Out), K(1.0f, B) });
			S.Channels.Add(NHand, { H(0, TEXT("fore"), Zero), H(1.0f, TEXT("fore"), Zero) });
			S.Channels.Add(NHatch, { K1(0, 0), K1(0.12f, 0), K1(0.22f, Open * 1.08f, ESOEase::Back), K1(0.26f, Open), K1(0.74f, Open), K1(0.79f, 0, ESOEase::In) });
			Ev(S, 0.14f, TEXT("sfx"), TEXT("flapopen"));
			Ev(S, 0.26f, TEXT("fx"), TEXT("intake"), 420);
			Ev(S, 0.79f, TEXT("sfx"), TEXT("flapclose"));
			Ev(S, 0.8f, TEXT("fx"), TEXT("charge"), 110);
			Ev(S, 0.8f, TEXT("sfx"), TEXT("charge"));
			return S;
		}
		if (Own == TEXT("vr_lmg") || Own == TEXT("vr_fusion") || Own == TEXT("vr_rocket") || bHorror)
		{
			// a cover, a hatch or a lid lifted on what is inside and let down again; a living gun's hatch breathes
			const bool bBrood = Style == TEXT("brood"), bBile = Style == TEXT("bile");
			const float Open = Own == TEXT("vr_lmg") ? 1.15f * 0.5f : Own == TEXT("vr_fusion") ? 1.4f * 0.45f : Own == TEXT("vr_rocket") ? 1.5f * 0.4f
				: (bBrood ? 1.25f : bBile ? -1.35f : 1.45f) * 0.45f;
			const F6 Lid{ 0, 0.02f, 0, -0.2f, 0, -0.4f };
			FSOReloadSegment S = Seg(1.3f);
			S.Channels.Add(NGun, { K(0, B), K(0.3f, B.Add(1, 0.005f)), K(0.55f, B.Add(1, -0.003f)), K(0.8f, B.Add(3, 0.02f), ESOEase::Out), K(1.0f, B) });
			S.Channels.Add(NHand, { H(0, TEXT("fore"), Zero), H(0.14f, TEXT("hatch"), Lid), H(0.3f, TEXT("hatch"), Lid.Add(1, 0.01f)), H(0.42f, TEXT("fore"), Zero),
				H(0.66f, TEXT("fore"), Zero), H(0.74f, TEXT("hatch"), Lid.Add(1, -0.005f)), H(0.8f, TEXT("hatch"), Lid.Add(1, -0.015f), ESOEase::Out), H(1.0f, TEXT("fore"), Zero) });
			S.Channels.Add(NHatch, bHorror
				? TArray<FSOKey>{ K1(0, 0), K1(0.16f, 0), K1(0.26f, Open * 1.15f, ESOEase::Back), K1(0.34f, Open * 0.9f), K1(0.44f, Open * 1.05f), K1(0.54f, Open * 0.9f),
					K1(0.64f, Open), K1(0.76f, Open), K1(0.8f, -Open * 0.06f, ESOEase::Out), K1(0.86f, 0) }
				: TArray<FSOKey>{ K1(0, 0), K1(0.16f, 0), K1(0.26f, Open * 1.08f, ESOEase::Back), K1(0.32f, Open), K1(0.76f, Open), K1(0.8f, 0, ESOEase::In) });
			Ev(S, 0.2f, TEXT("sfx"), TEXT("hatchopen"));
			Ev(S, 0.8f, TEXT("sfx"), TEXT("hatchclose"));
			if (bHorror)
			{
				Ev(S, 0.24f, TEXT("drip"), TEXT("hatch"));
				Ev(S, 0.84f, TEXT("drip"), TEXT("hatch"));
			}
			else
			{
				Ev(S, 0.82f, TEXT("fx"), TEXT("charge"), 110);
			}
			return S;
		}
		// anything else: a tap under it and the light coming up
		FSOReloadSegment S = Seg(0.8f);
		S.Channels.Add(NGun, { K(0, B), K(0.5f, B), K(0.58f, B.Add(1, 0.01f), ESOEase::Out), K(1.0f, B) });
		S.Channels.Add(NHand, { H(0, TEXT("fore"), Zero), H(0.4f, TEXT("magbase"), { 0, -0.035f, 0, -0.1f, 0, -0.15f }),
			H(0.56f, TEXT("magbase"), { 0, -0.006f, 0, -0.1f, 0, -0.15f }, ESOEase::Out), H(1.0f, TEXT("fore"), Zero) });
		Ev(S, 0.56f, TEXT("sfx"), TEXT("tap"));
		Ev(S, 0.6f, TEXT("fx"), TEXT("charge"), 110);
		return S;
	}

	TArray<FSOReloadSegment> BuildInspect(FName Arch, bool bEnergy, bool bHorror, bool bHandgun)
	{
		const FName Own = Arch;
		const FName Style = GetStyle(Arch);
		// Where the gun is held and how it is turned to be looked at is a SHOW, as a reload's is (the channel "show":
		// USOViewmodelComponent, Data/reload_shows.json "look_left" / "look_right"): the firing hand low in the picture
		// and the gun turned up about it, its left flank to the eyes, then its top and right (the owner, 2026-11-28:
		// "the player tilts the gun the wrong way and is not seeable ... gun should tilt so player sees the gun on the
		// left side of the screen like in reloads"). Until then the gun channel turned the gun whole from its ready hold,
		// its muzzle swung to the right about its middle: a rifle showed its flank, but a gun with a deep stock showed
		// its butt, a heavy gun its back plate, and a handgun was held out at arm's length with the forearm across the
		// picture. The gun channel carries only the small moves of the handling now (a tilt, a settle), from nothing.
		const F6 L = Zero, R = Zero;
		const TCHAR* LookL = TEXT("look_left");
		const TCHAR* LookR = TEXT("look_right");
		bool bRight = false;
		FSOReloadSegment Check = InspectCheck(Style, Own, bHorror, L, R, bRight);
		Check.Channels.Add(NShow, { H(0, bRight ? LookR : LookL, Zero), H(1.0f, bRight ? LookR : LookL, Zero) });
		TArray<FSOReloadSegment> Segs;
		// up into the eyes' view, the left flank turned to them
		FSOReloadSegment Lift = Seg(0.45f);
		Lift.Channels.Add(NGun, { K(0, Zero), K(0.72f, L.Add(1, 0.006f), ESOEase::Out), K(1.0f, L) });
		Lift.Channels.Add(NShow, { H(0, TEXT("fore"), Zero), H(1.0f, LookL, Zero, ESOEase::Out) });
		Lift.Channels.Add(NHand, { H(0, TEXT("fore"), Zero), H(1.0f, TEXT("fore"), Zero) });
		Ev(Lift, 0.05f, TEXT("sfx"), TEXT("pouch"));                 // (the rustle of a gun handled)
		Segs.Add(Lift);
		const F6 L2 = L.Add(5, -0.05f).Add(3, 0.02f);
		if (!bRight)
		{
			Segs.Add(Check);
		}
		else
		{
			// (a look at the left flank first, and a good one: it is the look that shows the whole gun, and at 0.45 s a
			// gun whose check is on its right spent two thirds of its inspect turned away from it)
			FSOReloadSegment Look = Seg(0.85f);
			Look.Channels.Add(NGun, { K(0, L), K(1.0f, L2) });
			Look.Channels.Add(NShow, { H(0, LookL, Zero), H(1.0f, LookL, Zero) });
			Look.Channels.Add(NHand, { H(0, TEXT("fore"), Zero), H(1.0f, TEXT("fore"), Zero) });
			Segs.Add(Look);
		}
		// turned over: the top and the right flank (the support hand stays on its hold: keyed from where it was, the hand
		// flew out and back between two grips that were the same)
		FSOReloadSegment Turn = Seg(0.55f);
		Turn.Channels.Add(NGun, { K(0, bRight ? L2 : L), K(1.0f, R) });
		Turn.Channels.Add(NShow, { H(0, LookL, Zero), H(1.0f, LookR, Zero) });
		Turn.Channels.Add(NHand, { H(0, TEXT("fore"), Zero), H(1.0f, TEXT("fore"), Zero) });
		Segs.Add(Turn);
		if (bRight)
		{
			Segs.Add(Check);
		}
		// a moment to look at it, and back into the hands' hold, settling
		const F6 R2 = R.Add(5, 0.06f).Add(3, -0.03f);
		FSOReloadSegment Look = Seg(bRight ? 0.3f : 0.45f);
		Look.Channels.Add(NGun, { K(0, R), K(1.0f, R2) });
		Look.Channels.Add(NShow, { H(0, LookR, Zero), H(1.0f, LookR, Zero) });
		Look.Channels.Add(NHand, { H(0, TEXT("fore"), Zero), H(1.0f, TEXT("fore"), Zero) });
		Segs.Add(Look);
		FSOReloadSegment Back = Seg(0.42f);
		Back.Channels.Add(NGun, { K(0, R2), K(0.8f, R2.Scale(-0.06f)), K(1.0f, Zero) });
		Back.Channels.Add(NShow, { H(0, LookR, Zero), H(1.0f, TEXT("fore"), Zero) });
		Back.Channels.Add(NHand, { H(0, TEXT("fore"), Zero), H(1.0f, TEXT("fore"), Zero) });
		Segs.Add(Back);
		// A long gun is looked at with the support hand UNDER it. In the first look, its left flank to the eyes: at its
		// magazine (or, where it has none, under the receiver ahead of the grip). Turned over for the second look, its
		// right flank up: laid in the palm, the hand across the left flank that is now underneath (the rig's "cradle").
		// The hand leaves the fore end as the gun comes up and goes back to it as the gun comes down. Left on the fore
		// end, with the gun turned up to the eyes, the forearm lay along the gun from the foot of the picture and hid
		// its flank; left at the magazine through the second look, the magazine stood out to the right of the rolled
		// gun and the hand with it, an open palm held up beside the gun (the pictures of the rebuilt inspect). A
		// handgun's support hand stays wrapped round the firing hand.
		// A handgun is looked at with its butt stood in the support hand's palm (the rig's "cup"): wrapped round the
		// firing hand as it shoots, the support hand covered the gun's whole left flank, the one the first look shows.
		{
			const FName NRest(bHandgun ? TEXT("cup") : TEXT("mag")), NCradle(bHandgun ? TEXT("cup") : TEXT("cradle")), NLookR(LookR);
			for (int32 i = 0; i < Segs.Num(); ++i)
			{
				TArray<FSOKey>* Keys = Segs[i].Channels.Find(NHand);
				const TArray<FSOKey>* Shown = Segs[i].Channels.Find(NShow);
				if (!Keys)
				{
					continue;
				}
				for (int32 k = 0; k < Keys->Num(); ++k)
				{
					const bool bFirst = i == 0 && k == 0, bLast = i == Segs.Num() - 1 && k == Keys->Num() - 1;
					if ((*Keys)[k].Anchor != NFore || bFirst || bLast)
					{
						continue;
					}
					// (which look the gun is in as the hand is there: the segment's show at that moment)
					FName InLook;
					for (int32 s = 0; Shown && s < Shown->Num(); ++s)
					{
						if ((*Shown)[s].T <= (*Keys)[k].T + 1e-4f || s == 0)
						{
							InLook = (*Shown)[s].Anchor;
						}
					}
					(*Keys)[k].Anchor = InLook == NLookR ? NCradle : NRest;
				}
			}
		}
		for (FSOReloadSegment& S : Segs)
		{
			for (FSOReloadEvent& E : S.Events)
			{
				if (E.Name == TEXT("fx"))
				{
					E.Count = FMath::RoundToInt(E.Count * S.Duration);   // (written as thousandths of the segment: now ms)
				}
			}
		}
		return Segs;
	}

	FSOReloadSegment BuildInspectReturn(const FSOReloadPose& From, float Seconds)
	{
		FSOReloadSegment S = Seg(FMath::Max(Seconds, 0.05f));
		const F6 Gun{ From.Gun[0], From.Gun[1], From.Gun[2], From.Gun[3], From.Gun[4], From.Gun[5] };
		S.Channels.Add(NGun, { K(0, Gun), K(1.0f, Zero, ESOEase::Out) });
		S.Channels.Add(NShow, { H(0, TEXT("cur"), Zero), H(1.0f, TEXT("fore"), Zero, ESOEase::Out) });
		S.Channels.Add(NHand, { H(0, TEXT("cur"), Zero), H(0.85f, TEXT("fore"), Zero), H(1.0f, TEXT("fore"), Zero) });
		auto Home = [&S](FName Name, float V)
		{
			if (FMath::Abs(V) > 1e-5f)
			{
				S.Channels.Add(Name, { K1(0, V), K1(1.0f, 0, ESOEase::Out) });
			}
		};
		Home(NSlide, From.Slide);
		Home(NBolt, From.Bolt);
		Home(NCharge, From.Charge);
		Home(NChargeUp, From.ChargeUp);
		Home(NPump, From.Pump);
		Home(NBoltRot, From.BoltRot);
		Home(NCrane, From.Crane);
		Home(NHatch, From.Hatch);
		// (a cylinder stops on the next chamber: every sixth of a turn looks as it did)
		if (FMath::Abs(From.Spin) > 1e-5f)
		{
			const float Step = UE_TWO_PI / 6.0f;
			S.Channels.Add(NSpin, { K1(0, From.Spin), K1(1.0f, FMath::CeilToFloat(From.Spin / Step - 1e-3f) * Step, ESOEase::Out) });
		}
		const F6 Mag{ From.Mag[0], From.Mag[1], From.Mag[2], From.Mag[3], From.Mag[4], From.Mag[5] };
		bool bMag = false;
		for (const float V : Mag.V)
		{
			bMag |= FMath::Abs(V) > 1e-5f;
		}
		if (bMag)
		{
			S.Channels.Add(NMag, { K(0, Mag), K(1.0f, Zero, ESOEase::Out) });
		}
		return S;
	}
}
