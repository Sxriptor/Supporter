// The view of whoever flies: the cockpit around the head, the head itself, and the camera that follows outside.
#include "Air/AirFlight.h"

#include "Audio/GameAudio.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Shared/LowPoly.h"

namespace AirCockpitLocal
{
	static const FLinearColor Black(.030f,.034f,.040f), Dark(.075f,.085f,.100f), Rim(.17f,.19f,.21f), Screen(.004f,.010f,.009f);
	static const FLinearColor Noodle(.12f,.36f,.78f), Sleeve(.03f,.17f,.15f);

	/** The board with the screens: from its upper edge to its lower edge, seen from the eye. */
	struct FBoard
	{
		FVector Top, Bottom;
		double Inner, Outer, From, To;
	};
	static FBoard GetBoard(bool bJet)
	{
		return bJet ? FBoard{{61,0,-17.5},{47,0,-37},2.4,21.5,.04,.55} : FBoard{{60,0,-18},{47,0,-37},2.2,17.5,.04,.52};
	}

	/** A plate lying on the board. Lift brings it towards the eye. */
	static void AddPlate(FLowPoly& M,const FBoard& B,double Y,double Width,double From,double To,double Lift,double Thick,const FLinearColor& Color)
	{
		const FVector Along = B.Top-B.Bottom;
		const double Lean = FMath::RadiansToDegrees(FMath::Atan2(Along.X,Along.Z));
		const FRotator Turn(-Lean,0,0);
		const FVector Out = -Turn.Vector();
		const FVector Middle = FMath::Lerp(B.Top,B.Bottom,(From+To)*.5)+FVector(0,Y,0)+Out*(Lift-Thick*.5);
		M.AddBox(Middle,{Thick,Width,Along.Size()*(To-From)},Color,Turn);
	}

	static void AddBoard(FLowPoly& M,const FBoard& B,double Half,const FLinearColor& Face)
	{
		AddPlate(M,B,0,Half*2,-.02,1.3,0,3,Face);
		for (int S : {-1,1})
		{
			const double Middle = S*(B.Inner+B.Outer)*.5, Width = B.Outer-B.Inner;
			AddPlate(M,B,Middle,Width+2.6,B.From-.045,B.To+.045,.7,.9,Black);
			AddPlate(M,B,Middle,Width,B.From,B.To,.8,.3,Screen);
			// Keys along both sides
			for (int I=0; I<6; ++I)
			{
				const double T = FMath::Lerp(B.From,B.To,(I+.5)/6.);
				for (int E : {-1,1}) AddPlate(M,B,Middle+E*(Width*.5+.7),.75,T-.018,T+.018,1.05,.5,Rim);
			}
			// Knobs, a striped handle and small lamps next to them
			for (int I=0; I<3; ++I)
			{
				const double T = .10+I*.19, Y = S*(B.Outer+5.4);
				if (Y*S+2>Half) continue;
				AddPlate(M,B,Y,2.2,T-.05,T+.05,1.2,1.6,I==1 ? FLinearColor(.55f,.36f,.02f) : Rim);
				AddPlate(M,B,Y+S*3.1,.8,T-.02,T+.02,.5,.6,I==0 ? FLinearColor(.1f,.9f,.3f,.45f) : FLinearColor(.9f,.45f,.05f,.5f));
			}
		}
	}

	static void AddJet(FLowPoly& M)
	{
		const FLinearColor Frame(.20f,.27f,.36f), Edge(.045f,.055f,.07f), Rivet(.34f,.41f,.50f);
		const FBoard B = GetBoard(true);
		AddBoard(M,B,43,Dark);
		// Glare shield with the box of the head-up display on it
		M.AddBox({74,0,-16.2},{26,92,2.6},Black);
		M.AddBox({62,0,-14.6},{9,32,2},Black);
		M.AddBox({70,0,-13.6},{12,22,4},Dark);
		M.AddBar({64,0,-13},{67,0,-11.6},3.4,3,FLinearColor(.02f,.10f,.06f),10);
		for (int S : {-1,1})
		{
			// The frame of its glass, wider at the bottom
			M.AddBar({64,S*16.4,-13},{64,S*16.4,3},.55,.5,Black);
			M.AddBar({64,S*16.4,3},{64,S*12.6,15.5},.5,.3,Black);
		}
		M.AddBar({64,-12.6,15.5},{64,12.6,15.5},.18,.18,FLinearColor(.10f,.45f,.34f,.85f));

		// The bow of the canopy: round, with a dark seal on the inside
		const auto Bow = [&M](double X,double Lean,double Half,double Low,double Rise,double Thick,const FLinearColor& Color)
		{
			TArray<FVector> Way;
			TArray<double> Fat;
			for (int I=-9; I<=9; ++I)
			{
				const double A = FMath::DegreesToRadians(I*10.5);
				Way.Add({X-Lean*FMath::Cos(A),Half*FMath::Sin(A),Low+Rise*FMath::Cos(A)});
				Fat.Add(Thick*(1.+.35*FMath::Abs(I)/9.));
			}
			M.AddNoodle(Way,Fat,Color,10);
		};
		Bow(74,6,62,-23,49,3.1,Frame);
		Bow(71,6,60,-23,46.6,1.5,Edge);
		Bow(-46,-4,60,-20,54,4.6,Frame);
		for (int I=-7; I<=7; ++I)
		{
			if (FMath::Abs(I)<2) continue;
			const double A = FMath::DegreesToRadians(I*11.);
			M.AddBall({70.2-6*FMath::Cos(A),61.2*FMath::Sin(A),-23+48.2*FMath::Cos(A)},{.55,.55,.55},Rivet);
		}
		// Three mirrors: sky above, the plane's own back below
		for (int I : {-1,0,1})
		{
			const double A = FMath::DegreesToRadians(I*47.);
			const FVector Middle(65.5-5*FMath::Cos(A),59*FMath::Sin(A),-23+45.6*FMath::Cos(A));
			const FRotator Turn(0,-I*8.,I*47.);
			const double Wide = I ? 15. : 21.;
			const FVector Down = Turn.RotateVector(FVector(0,0,-1));
			M.AddBox(Middle,{2.2,Wide,5.2},Edge,Turn);
			M.AddBox(Middle+Turn.RotateVector(FVector(-1.2,0,.85)),{.3,Wide-1.4,2.5},FLinearColor(.16f,.27f,.42f),Turn);
			M.AddBox(Middle+Turn.RotateVector(FVector(-1.2,0,-1.25)),{.3,Wide-1.4,1.7},FLinearColor(.10f,.10f,.085f),Turn);
			M.AddBox(Middle+Down*1.5+Turn.RotateVector(FVector(-1.4,0,0)),{.3,Wide*.3,1.4},Frame,Turn);
		}
		for (int S : {-1,1})
		{
			// Sills along the sides, and the consoles under them
			M.AddBar({72,S*62.,-26},{-48,S*61.,-23},4.6,4.6,Frame,8);
			M.AddBar({70,S*57.5,-23.5},{-48,S*56.5,-20.5},1.3,1.3,Edge);
			M.AddBox({34,S*52.,-34},{90,15,14},Dark,FRotator(0,0,S*18.));
			M.AddBox({12,S*39.,-43},{96,22,5},Dark);
			for (int I=0; I<5; ++I)
			{
				M.AddBox({38.-I*10,S*39.,-40.2},{7,15,1},Black);
				M.AddBar({38.-I*10,S*(35.+I%2*6),-40},{38.-I*10,S*(35.+I%2*6),-37.6},1.1,.9,I%3 ? Rim : FLinearColor(.7f,.08f,.03f));
			}
		}
		// The seat behind the head
		M.AddBox({-30,0,-6},{10,30,46},Dark,FRotator(8,0,0));
		M.AddBox({-26,0,16},{8,20,14},FLinearColor(.05f,.045f,.04f));
	}

	static void AddHelicopter(FLowPoly& M)
	{
		const FLinearColor Frame(.23f,.26f,.27f), Edge(.055f,.062f,.07f), Teal(.035f,.36f,.30f), Rivet(.42f,.46f,.48f);
		const FBoard B = GetBoard(false);
		AddBoard(M,B,29,Teal);
		// The hood over the instruments is round
		M.AddNoodle(TArray<FVector>{{52,-31,-37},{57,-31,-24},{62,-24,-18.4},{65,-8,-16.8},{65,8,-16.8},{62,24,-18.4},{57,31,-24},{52,31,-37}},
			TArray<double>{2.4,2.4,2.5,2.6,2.6,2.5,2.4,2.4},Black,10);
		M.AddBox({76,0,-19.6},{26,54,3},Black);
		// A gauge and a compass on top of it
		M.AddBox({62,-11,-12.6},{5,7.4,6.6},Black);
		M.AddBar({59.3,-11,-12.4},{58.9,-11,-12.4},2.5,2.5,FLinearColor(.5f,.55f,.5f,.8f),12);
		M.AddBar({58.9,-11,-12.4},{58.7,-11,-12.4},2.1,2.1,Black,12);
		M.AddBall({62,3,-12.8},{2.7,2.7,2.7},FLinearColor(.18f,.2f,.22f));
		M.AddBar({59.6,3,-12.8},{59.2,3,-12.8},1.5,1.5,FLinearColor(.45f,.6f,.75f,.75f),12);
		for (int S : {-1,1})
		{
			// Windscreen posts, sills and the beams above, all of plate with rivets
			const FVector Foot(74,S*43.,-25), Head(56,S*36.,27);
			M.AddBar(Foot,Head,3.4,3.1,Frame,4);
			M.AddBar(Foot+FVector(-2.6,-S*2.6,1),Head+FVector(-2.6,-S*2.4,-1),1,1,Edge);
			for (int I=1; I<8; ++I) M.AddBall(FMath::Lerp(Foot,Head,I/8.)+FVector(-3.4,-S*.4,0),{.45,.45,.45},Rivet);
			M.AddBar(Foot,{6,S*52.,-27},3.4,3.6,Frame,4);
			M.AddBar({6,S*52.,-27},{-50,S*52.,-25},3.6,3.6,Frame,4);
			M.AddBar(Head,{-50,S*42.,34},3.4,3.4,Frame,4);
			M.AddBar({6,S*52.,-27},{-2,S*41.,32},2.8,2.8,Frame,4);
			// Handles to climb in with
			M.AddNoodle(TArray<FVector>{{52,S*40.,17},{46,S*37.,13},{40,S*39.,0},{40,S*42.,-9},{46,S*44.,-15}},TArray<double>{.9,.9,.9,.9,.9},Edge,8);
			M.AddBox({8,S*39.,-41},{90,18,5},Dark);
			for (int I=0; I<4; ++I)
			{
				M.AddBox({32.-I*11,S*39.,-38.2},{8,13,1},Black);
				M.AddBar({32.-I*11,S*(36.+I%2*5),-38},{32.-I*11,S*(36.+I%2*5),-35.6},1,.8,I%3 ? Rim : FLinearColor(.7f,.4f,.02f));
			}
		}
		M.AddBar({74,-43,-25},{74,43,-25},3.2,3.2,Frame,4);
		M.AddBox({57,0,29},{7,74,6},Frame);
		M.AddBox({53.4,0,26.6},{1.6,70,2},Edge);
		for (int I=-7; I<=7; ++I) M.AddBall({53.2,I*4.7,30},{.45,.45,.45},Rivet);
		// Roof with switches
		M.AddBox({4,0,35.5},{104,78,4},Dark);
		M.AddBox({26,0,32},{34,20,4},Black);
		for (int I=0; I<8; ++I) M.AddBox({14.+I/2*8.,I%2 ? 4. : -4.,29.6},{2,3,1},I==3 ? FLinearColor(.9f,.45f,.05f,.5f) : Rim);
		// Wiper
		M.AddBar({75,31,-20},{66,27,8},.5,.35,Edge);
		M.AddBox({-34,0,-4},{10,34,50},Dark,FRotator(8,0,0));
	}

	static void AddJetWings(FLowPoly& M)
	{
		// The same as in JetModel
		const FLinearColor Grey(.23f,.28f,.33f), Tail(.075f,.095f,.12f);
		M.AddBar({-548,0,0},{40,0,0},82,92,Grey,8);
		for (int S : {-1,1})
		{
			const double Y = S;
			M.AddBox({-95,Y*248,-15},{212,538,21},Grey,FRotator(0,Y*36,0));
			M.AddBox({-441,Y*136,84},{145,21,210},Tail,FRotator(29,0,Y*19));
			M.AddBox({-455,Y*180,0},{130,240,15},Grey,FRotator(0,Y*25,0));
			M.AddBar({-326,Y*434,-18},{-90,Y*434,-18},13,4,Tail);
		}
	}

	static void AddHelicopterWings(FLowPoly& M)
	{
		const FLinearColor Olive(.14f,.18f,.11f), Metal(.03f,.04f,.05f);
		M.AddBox({0,0,-25},{115,640,20},Olive);
		M.AddBar({-160,0,35},{-820,0,96},75,20,Olive);
		M.AddBox({-709,0,80},{65,290,14},Olive);
		for (int S : {-1,1})
		{
			M.AddBar({-92,245.*S,-55},{127,245.*S,-55},36,36,Metal);
			M.AddBox({0,103.*S,-151},{470,13,14},Metal);
		}
	}

	/** A noodle hand on a grip. The grip turns around the origin. */
	static void AddHand(FLowPoly& M,double Side,bool bLever)
	{
		if (bLever)
		{
			M.AddBar({-4,0,-9},{0,0,-1},1.1,1.1,Rim);
			M.AddBar({-2.4,0,-.6},{5,0,.8},1.7,1.8,Black,8);
		}
		else
		{
			M.AddBar({0,0,-14},{0,0,-3},1.1,1.1,Rim);
			M.AddBar({0,0,-4},{1.4,0,4.4},1.6,1.9,Black,8);
			M.AddBar({.6,0,4.4},{.4,0,5.2},.6,.5,FLinearColor(.8f,.06f,.03f));
		}
		M.AddEgg({-.8,Side*.6,.6},{3.2,2.9,2.8},Noodle);
		for (int I=0; I<3; ++I) M.AddEgg({1.9,Side*(-1.2+I*.2),2.-I*1.5},{1.4,1.9,.95},Noodle);
		M.AddNoodle(TArray<FVector>{{-3.2,Side*1.2,-.4},{-10,Side*3.,-4},{-20,Side*5.,-9},{-32,Side*4.,-13}},TArray<double>{2.5,3.1,3.7,4.2},Sleeve,12);
	}
}

void AAirFlight::GetPane(int32 Index,FVector (&Out)[4]) const
{
	const AirCockpitLocal::FBoard B = AirCockpitLocal::GetBoard(bJet);
	const double Left = Index==0 ? -B.Outer : B.Inner, Right = Index==0 ? -B.Inner : B.Outer;
	const FVector Along = B.Top-B.Bottom;
	const FVector Raise = FVector(-Along.Z,0,Along.X).GetSafeNormal()*.85;
	const FVector Top = FMath::Lerp(B.Top,B.Bottom,B.From)+Raise, Low = FMath::Lerp(B.Top,B.Bottom,B.To)+Raise;
	Out[0] = {Top.X,Left,Top.Z};
	Out[1] = {Top.X,Right,Top.Z};
	Out[2] = {Low.X,Right,Low.Z};
	Out[3] = {Low.X,Left,Low.Z};
	for (FVector& Point : Out) Point = GetActorTransform().TransformPosition(GetEye()+Point);
}

void AAirFlight::GetGlass(FVector (&Out)[4]) const
{
	if (bJet)
	{
		Out[0] = {64,-13.6,15};
		Out[1] = {64,13.6,15};
		Out[2] = {64,16,-11.6};
		Out[3] = {64,-16,-11.6};
	}
	else
	{
		Out[0] = {60,-27,22};
		Out[1] = {60,27,22};
		Out[2] = {60,27,-10.5};
		Out[3] = {60,-27,-10.5};
	}
	for (FVector& Point : Out) Point = GetActorTransform().TransformPosition(GetEye()+Point);
}

void AAirFlight::DressCockpit()
{
	using namespace AirCockpitLocal;
	Skin = Body->GetStaticMesh();
	const bool bFast = bJet;
	Panel->SetStaticMesh(LowPoly::GetMesh(bFast ? TEXT("AirSeatJet") : TEXT("AirSeatHelicopter"),[bFast](FLowPoly& M)
	{
		if (bFast) AddJet(M);
		else AddHelicopter(M);
	}));
	Panel->SetRelativeLocation(GetEye());
	GripPart->SetStaticMesh(LowPoly::GetMesh(TEXT("AirGrip"),[](FLowPoly& M) { AddHand(M,1,false); }));
	HandlePart->SetStaticMesh(LowPoly::GetMesh(TEXT("AirHandle"),[](FLowPoly& M) { AddHand(M,-1,true); }));
	for (UStaticMeshComponent* Part : {Panel.Get(),GripPart.Get(),HandlePart.Get()})
	{
		Part->CastShadow = false;
		Heat::Set(Part,.12f);
	}
}

void AAirFlight::Camera()
{
	Lens->SetFieldOfView(90);
	Lens->SetRelativeLocationAndRotation(bOutside ? FVector(-1770,0,310) : GetEye(),FRotator::ZeroRotator);
	bChaseSet = false;
	Panel->SetVisibility(!bOutside);
	GripPart->SetVisibility(!bOutside);
	HandlePart->SetVisibility(!bOutside);
	// Wings and tail are there when the pilot looks round, without the hull that would be around the head
	const bool bFast = bJet;
	Body->SetStaticMesh(bOutside ? Skin.Get() : LowPoly::GetMesh(bFast ? TEXT("AirWingsJet") : TEXT("AirWingsHelicopter"),[bFast](FLowPoly& M)
	{
		if (bFast) AirCockpitLocal::AddJetWings(M);
		else AirCockpitLocal::AddHelicopterWings(M);
	}));
	Motor->SetVisibility(bOutside);
	Blades->SetVisibility(bOutside && !bJet);
}

void AAirFlight::MoveCamera(float Dt)
{
	if (!bLocalSeat || bWrecked) return;
	const double Time = GetWorld()->GetTimeSeconds();
	const FQuat Turn = GetActorQuat();
	const float Speed = float(Motion.Size());

	// What shakes: a stall, a hard turn, full power, the rotor, the gun
	const float Rough = bJet
		? (bStalled ? .7f : 0.f)+FMath::Clamp((float(GForce)-6.f)/5.f,0.f,.8f)+(EnginePower>1.12 ? .16f : .03f)
		: .08f+FMath::Clamp(Speed/7000.f,0.f,1.f)*.16f+(bHover ? 0.f : .03f);
	Rumble = FMath::FInterpTo(Rumble,Rough+(Cycle>0 && Display.Rounds>0 ? .22f : 0.f),Dt,9.f);
	const auto Noise = [Time](double Pace,double Row) { return double(FMath::PerlinNoise1D(float(FMath::Fmod(Time*Pace,1000.)+Row))); };
	const FRotator Shake(Noise(19,3.3)*Rumble*.75,Noise(17,71.7)*Rumble*.6,Noise(15,37.1)*Rumble*1.);

	const float Boosted = bJet ? FMath::Clamp(float(EnginePower)-1.f,0.f,.65f)/.65f : 0.f;
	Lens->SetFieldOfView(90.f+Boosted*6.f);
	if (!bOutside)
	{
		// The head is heavy: it lags behind the seat, and looks into the turn a little
		const FVector Want(Boosted*-2.2,FMath::Clamp(-YawRate*.02,-1.5,1.5),FMath::Clamp((1.-GForce)*(bJet ? .32 : .9),-2.4,1.8));
		Sway = FMath::VInterpTo(Sway,Want,Dt,6.f);
		Peek.Pitch = FMath::FInterpTo(Peek.Pitch,FMath::Clamp(PitchRate*(bJet ? .1 : .02),-2.,5.),Dt,5.);
		Peek.Yaw = FMath::FInterpTo(Peek.Yaw,FMath::Clamp(YawRate*.05,-3.,3.),Dt,5.);
		Lens->SetRelativeLocationAndRotation(GetEye()+Sway+FVector(0,Noise(23,11.)*Rumble*.4,Noise(21,55.)*Rumble*.5),
			(HeadTurn+Peek+Shake).Quaternion());
		// The hands do what the controls do
		const FVector2D Push = bJet ? Stick : FVector2D(FMath::Clamp(RollRate/150.,-1.,1.),FMath::Clamp(PitchRate/110.,-1.,1.));
		Hand = FMath::Vector2DInterpTo(Hand,Push,Dt,14.f);
		const double Lift = bJet ? FMath::Clamp(EnginePower/1.65,0.,1.) : double(Lever);
		GripPart->SetRelativeLocationAndRotation(GetEye()+(bJet ? FVector(43,33,-22) : FVector(42,3,-27)),FRotator(Hand.Y*15.,0,Hand.X*17.));
		HandlePart->SetRelativeLocationAndRotation(GetEye()+(bJet ? FVector(35+Lift*8,-33,-21) : FVector(40,-30,-27+Lift*8)),
			FRotator(bJet ? 0. : Lift*22.-8.,0,0));
		return;
	}
	// Outside: on a rubber band, so the aircraft is seen to roll and to pull before the picture follows
	FRotator Level = GetActorRotation();
	if (!bJet && FMath::Abs(Level.Pitch)<65.)
	{
		Level.Pitch *= .45;
		Level.Roll *= .2;
	}
	const FQuat Goal = Level.Quaternion();
	if (!bChaseSet) Chase = Goal;
	bChaseSet = true;
	Chase = FQuat::Slerp(Chase,Goal,1.f-FMath::Exp(-Dt*(bJet ? 5.5f : 4.f))).GetNormalized();
	Reach = FMath::FInterpTo(Reach,bJet ? 1450.f+Speed*.012f+Boosted*260.f : 1650.f+Speed*.03f,Dt,3.f);
	const FQuat Look = Chase*HeadTurn.Quaternion();
	FVector Place = GetActorLocation()+Look.RotateVector(FVector(-Reach,0,bJet ? 330. : 420.));
	const UGunshipHub* H = UGunshipHub::Get(this);
	if (H && H->Place) Place.Z = FMath::Max(Place.Z,double(H->Place->GroundZ(Place.X,Place.Y))+220.);
	Lens->SetWorldLocationAndRotation(Place,Look*(Shake*.35).Quaternion());
}

void AAirFlight::StepSound(float Dt)
{
	const bool bOn = bLocalSeat && !bWrecked && Display.Hull>0;
	if (!bOn)
	{
		StopSound();
		return;
	}
	if (!bSoundTried)
	{
		bSoundTried = true;
		// The turbine is the gunship's engine, turned faster
		if (bJet) EngineSound = GameAudio::Start(this,TEXT("plane_loop"),.01f,1.6f,true);
		WindSound = GameAudio::Start(this,TEXT("wind_loop"),.01f,1.f,true);
	}
	const float Speed = float(Motion.Size());
	if (EngineSound)
	{
		EngineSound->SetPitchMultiplier(1.35f+float(EnginePower)*.55f);
		EngineSound->SetVolumeMultiplier(.10f+float(EnginePower)*.12f);
	}
	if (WindSound)
	{
		const float Rush = FMath::Clamp(Speed/(bJet ? 30000.f : 8000.f),0.f,1.f);
		WindSound->SetPitchMultiplier(.8f+Rush*.7f+FMath::Clamp(float(GForce)-1.f,0.f,9.f)*.03f);
		WindSound->SetVolumeMultiplier(.02f+Rush*Rush*.3f);
	}
}

void AAirFlight::StopSound()
{
	for (UAudioComponent* Sound : {EngineSound.Get(),WindSound.Get()}) if (IsValid(Sound)) Sound->Stop();
	EngineSound = WindSound = nullptr;
}
