#include "Units/UnitModels.h"

#include "Shared/LowPoly.h"

namespace UnitModels
{
	struct FManPaint
	{
		FLinearColor Shirt, Trousers, Hat, Vest, Skin;
	};

	static const FLinearColor GunMetal(0.02f, 0.02f, 0.022f);
	static const FLinearColor BootBlack(0.025f, 0.02f, 0.018f);
	static const FLinearColor Charred(0.018f, 0.016f, 0.015f);
	static const FLinearColor PickupPaint(0.045f, 0.07f, 0.075f);

	static FManPaint GetManPaint(ETeam Team, int32 Look)
	{
		// Noodle people: blue ones are ours, red ones are not
		FLinearColor Skin(0.12f, 0.36f, 0.78f);
		if (Team == ETeam::Friendly)
		{
			// Blue-green, unlike anything in a desert town
			return {FLinearColor(0.04f, 0.13f, 0.14f), FLinearColor(0.05f, 0.12f, 0.12f), FLinearColor(0.03f, 0.10f, 0.12f), FLinearColor(0.02f, 0.05f, 0.06f), Skin};
		}
		if (Team == ETeam::Hostile)
		{
			// Always dark with a red scarf
			const FLinearColor Red(0.42f, 0.03f, 0.02f);
			Skin = FLinearColor(0.58f, 0.13f, 0.07f);
			switch (Look % 3)
			{
			case 0: return {FLinearColor(0.05f, 0.04f, 0.035f), FLinearColor(0.10f, 0.07f, 0.04f), Red, FLinearColor(0.10f, 0.06f, 0.03f), Skin};
			case 1: return {FLinearColor(0.16f, 0.05f, 0.03f), FLinearColor(0.03f, 0.03f, 0.03f), Red, FLinearColor(0.03f, 0.025f, 0.02f), Skin};
			default: return {FLinearColor(0.09f, 0.06f, 0.05f), FLinearColor(0.05f, 0.05f, 0.06f), Red, FLinearColor(0.14f, 0.09f, 0.04f), Skin};
			}
		}
		// Bright and without a vest
		const FLinearColor White(0.75f, 0.72f, 0.65f);
		Skin = FLinearColor(0.80f, 0.62f, 0.12f);
		switch (Look % 3)
		{
		case 0: return {White, White, White, White, Skin};
		case 1: return {FLinearColor(0.75f, 0.50f, 0.08f), FLinearColor(0.15f, 0.20f, 0.40f), FLinearColor(0.10f, 0.05f, 0.03f), FLinearColor(0.75f, 0.50f, 0.08f), Skin};
		default: return {FLinearColor(0.20f, 0.42f, 0.75f), White, FLinearColor(0.10f, 0.05f, 0.03f), FLinearColor(0.20f, 0.42f, 0.75f), Skin};
		}
	}

	static void AddTorso(FLowPoly& M, const FManPaint& P, ETeam Team, int32 Look)
	{
		// Each of the three leans another way
		const double Lean = (Look % 3 - 1) * 5.0;
		const FLinearColor EyeWhite(0.85f, 0.85f, 0.82f), Mouth(0.09f, 0.012f, 0.012f), Brow(0.03f, 0.018f, 0.012f);
		M.AddNoodle({FVector(0, 0, 84), FVector(0, 0, 104), FVector(0, 0, 122)}, {16.0, 18.0, 18.0}, P.Shirt, 16);
		M.AddNoodle({FVector(0, 0, 122), FVector(1, Lean, 141), FVector(0, Lean * 0.4, 160)}, {18.5, 18.0, 17.5}, P.Skin, 16);
		const double Top = Lean * 0.4;
		const bool bHostile = Team == ETeam::Hostile;
		for (const double Side : {-1.0, 1.0})
		{
			// One eye is always bigger
			const double Size = Side * (Look % 2 ? 1.0 : -1.0) > 0.0 ? 9.0 : 7.0;
			const FVector Eye(15.0, Lean * 0.8 + Side * 8.0, 151.0);
			M.AddEgg(Eye, FVector(Size), EyeWhite);
			M.AddEgg(Eye + FVector(Size * 0.72, -Side * Size * 0.12, 0.0), FVector(Size * 0.45), GunMetal, FRotator::ZeroRotator, 10);
			if (bHostile)
			{
				M.AddEgg(Eye + FVector(Size * 0.55, 0.0, Size * 0.85), FVector(3.5, 9.5, 2.4), Brow, FRotator(0.0, 0.0, Side * -26.0), 10);
			}
		}
		M.AddEgg(FVector(18.0, Lean, 135.0), bHostile ? FVector(2.5, 6.5, 2.2) : FVector(2.5, 5.0, 6.5), Mouth, FRotator::ZeroRotator, 12);
		if (Team == ETeam::Civilian)
		{
			M.AddEgg(FVector(-1, Top, 172), FVector(19, 19, 9), P.Hat);
			return;
		}
		M.AddEgg(FVector(0, 0, 88), FVector(20, 20, 5), P.Vest, FRotator::ZeroRotator, 16);
		if (Team == ETeam::Friendly)
		{
			// Too small for that head
			const FRotator Tilt(0.0, 0.0, Look % 2 ? 9.0 : -9.0);
			M.AddEgg(FVector(-1, Top, 168), FVector(20.5, 20.5, 16), P.Hat, Tilt, 16);
			M.AddEgg(FVector(-1, Top, 167), FVector(26, 26, 2.6), P.Hat, Tilt, 16);
			M.AddEgg(FVector(-21, 0, 108), FVector(11, 17, 19), P.Trousers);
		}
		else
		{
			M.AddEgg(FVector(0, 0, 107), FVector(21, 21, 13), P.Vest, FRotator::ZeroRotator, 16);
			M.AddEgg(FVector(0, 0, 125), FVector(22, 22, 6), P.Hat, FRotator::ZeroRotator, 16);
			M.AddEgg(FVector(0, Top, 168), FVector(19.5, 19.5, 7), P.Hat, FRotator::ZeroRotator, 16);
			M.AddEgg(FVector(-21, Top + 5, 166), FVector(5, 7, 4), P.Hat, FRotator(0, 0, 25), 10);
			M.AddEgg(FVector(-22, Top - 3, 158), FVector(3, 4, 9), P.Hat, FRotator(0, 0, -14), 10);
		}
	}

	static void AddLeg(FLowPoly& M, const FManPaint& P)
	{
		M.AddNoodle({FVector(0, 0, 2), FVector(5, 0, -34), FVector(0, 0, -70)}, {8.5, 7.0, 7.0}, P.Trousers, 10);
		M.AddEgg(FVector(7, 0, -73), FVector(18, 10.5, 7.5), BootBlack, FRotator::ZeroRotator, 12);
	}

	/** From the shoulders to a weapon held along +X. */
	static void AddArmsForward(FLowPoly& M, const FManPaint& P)
	{
		M.AddNoodle({FVector(0, 16, -10), FVector(12, 33, -26), FVector(37, 19, -18)}, {6.0, 5.5, 5.0}, P.Shirt, 10);
		M.AddNoodle({FVector(0, -16, -10), FVector(22, -31, -27), FVector(51, -3, -17)}, {6.0, 5.5, 5.0}, P.Shirt, 10);
		M.AddEgg(FVector(39, 18, -18), FVector(7.5), P.Skin, FRotator::ZeroRotator, 10);
		M.AddEgg(FVector(53, 4, -16), FVector(7.5), P.Skin, FRotator::ZeroRotator, 10);
	}

	static void AddRifle(FLowPoly& M)
	{
		M.AddBox(FVector(36, 16, -10), FVector(52, 7, 12), GunMetal);
		M.AddBox(FVector(78, 16, -8), FVector(36, 4, 4), GunMetal);
		M.AddBox(FVector(42, 16, -24), FVector(8, 5, 20), GunMetal, FRotator(-15, 0, 0));
	}

	static void AddMan(FLowPoly& M, const FManPaint& P, ETeam Team, int32 Look)
	{
		const FTransform Old = M.At;
		AddTorso(M, P, Team, Look);
		M.At = FTransform(FVector(0, 13, 80)) * Old;
		AddLeg(M, P);
		M.At = FTransform(FVector(0, -13, 80)) * Old;
		AddLeg(M, P);
		M.At = FTransform(FVector(0, 0, 130)) * Old;
		AddArmsForward(M, P);
		M.At = Old;
	}

	static FTransform BigMan(const FVector& Feet, const FRotator& Turn = FRotator::ZeroRotator)
	{
		return FTransform(Turn, Feet, FVector(ManScale));
	}

	static FName MeshName(const TCHAR* Part, int32 A, int32 B = 0, int32 C = 0)
	{
		return FName(*FString::Printf(TEXT("Unit_%s_%d_%d_%d"), Part, A, B, C));
	}

	UStaticMesh* Infected(int32 Look, bool bArms)
	{
		return LowPoly::GetMesh(MeshName(TEXT("Infected"), int32(bArms), Look % 2), [&](FLowPoly& M)
		{
			M.At = BigMan(FVector::ZeroVector);
			const FLinearColor Skin(0.32f, 0.43f, 0.21f), Rust(0.24f, 0.035f, 0.016f);
			const FLinearColor Cloth = Look % 2 ? Rust : FLinearColor(0.13f, 0.095f, 0.06f);
			if (!bArms)
			{
				M.AddNoodle({FVector(0,0,81), FVector(2,0,106), FVector(10,0,128)}, {16.,15.,21.}, Cloth, 12);
				M.AddEgg(FVector(19,0,147), FVector(17,18,21), Skin, FRotator(-18,0,10));
				M.AddEgg(FVector(34,0,137), FVector(4,10,6), GunMetal);
				for (int32 Tooth = -1; Tooth <= 1; ++Tooth)
					M.AddBox(FVector(38,Tooth*5,140), FVector(2,3,4), FLinearColor::White);
				for (double Side : {-1.,1.})
				{
					M.AddEgg(FVector(33,Side*8,152), FVector(6), GunMetal);
					M.AddEgg(FVector(38,Side*8,152), FVector(3), FLinearColor(1.f,0.52f,0.06f));
				}
				return;
			}
			for (double Side : {-1.,1.})
			{
				const FVector Wrist(72, Side*22, Side*10);
				M.AddBar(FVector(6,Side*13,0), FVector(40,Side*25,-6), 10,7,Cloth);
				M.AddBar(FVector(40,Side*25,-6), Wrist, 7,5,Skin);
				M.AddEgg(Wrist, FVector(9,6,6), Skin);
				for (int32 Finger = -1; Finger <= 1; ++Finger)
					M.AddBar(Wrist + FVector(5,Finger*4,0), Wrist + FVector(16,Finger*6,-5), 2,1,Skin);
			}
		});
	}

	UStaticMesh* Torso(ETeam Team, int32 Look)
	{
		return LowPoly::GetMesh(MeshName(TEXT("Torso"), static_cast<int32>(Team), Look % 3), [&](FLowPoly& M)
		{
			M.At = BigMan(FVector::ZeroVector);
			AddTorso(M, GetManPaint(Team, Look), Team, Look % 3);
			if (Team == ETeam::Friendly)
			{
				M.AddBox(FVector(22,0,166), FVector(10,18,9), GunMetal);
				M.AddBar(FVector(26,0,166), FVector(29,0,166), 4,4,FLinearColor::White,12);
			}
		});
	}

	UStaticMesh* Leg(ETeam Team, int32 Look)
	{
		return LowPoly::GetMesh(MeshName(TEXT("Leg"), static_cast<int32>(Team), Look % 3), [&](FLowPoly& M)
		{
			M.At = BigMan(FVector::ZeroVector);
			AddLeg(M, GetManPaint(Team, Look));
		});
	}

	UStaticMesh* Arms(ETeam Team, EUnitKind Kind, int32 Look)
	{
		return LowPoly::GetMesh(MeshName(TEXT("Arms"), static_cast<int32>(Team), Look % 3, static_cast<int32>(Kind)), [&](FLowPoly& M)
		{
			const FManPaint P = GetManPaint(Team, Look);
			M.At = BigMan(FVector::ZeroVector);
			if (Team == ETeam::Civilian)
			{
				for (const double Side : {-1.0, 1.0})
				{
					M.AddNoodle({FVector(0, Side * 16, -8), FVector(4, Side * 27, -28), FVector(0, Side * 23, -52)}, {6.0, 5.5, 5.0}, P.Shirt, 10);
					M.AddEgg(FVector(0, Side * 23, -56), FVector(7.5), P.Skin, FRotator::ZeroRotator, 10);
				}
				return;
			}
			AddArmsForward(M, P);
			if (Kind == EUnitKind::Rocketeer)
			{
				const FLinearColor Tube(0.12f, 0.13f, 0.05f);
				M.AddBar(FVector(-45, 20, 4), FVector(75, 20, 4), 7, 7, Tube);
				M.AddBar(FVector(75, 20, 4), FVector(105, 20, 4), 11, 2, FLinearColor(0.05f, 0.09f, 0.03f));
				M.AddBar(FVector(-60, 20, 4), FVector(-45, 20, 4), 11, 7, Tube);
			}
			else if (Kind == EUnitKind::MissileTeam)
			{
				const FLinearColor Tube(0.08f, 0.10f, 0.06f);
				M.AddBar(FVector(-65, 20, 8), FVector(100, 20, 8), 10, 10, Tube, 8);
				M.AddBox(FVector(40, 20, -6), FVector(24, 10, 18), GunMetal);
			}
			else
			{
				AddRifle(M);
			}
		});
	}

	UStaticMesh* Glow()
	{
		return LowPoly::GetMesh(TEXT("Unit_Glow"), [](FLowPoly& M)
		{
			M.AddBall(FVector::ZeroVector, FVector(16.0), FLinearColor(1.f, 1.f, 0.9f, 0.f));
		});
	}

	static void AddTruckShape(FLowPoly& M, const FLinearColor& Cab, const FLinearColor& Bed, const FLinearColor& Glass, const FLinearColor& Dark)
	{
		M.AddBox(FVector(0, 0, 78), FVector(680, 90, 22), Dark);
		M.AddBox(FVector(190, 0, 165), FVector(130, 230, 160), Cab);
		M.AddBox(FVector(200, 0, 200), FVector(116, 234, 50), Glass);
		M.AddBox(FVector(328, 0, 82), FVector(20, 230, 28), Dark);
		M.AddBox(FVector(-120, 0, 98), FVector(450, 236, 18), Bed);
		M.AddBox(FVector(-120, 114, 135), FVector(450, 8, 60), Bed);
		M.AddBox(FVector(-120, -114, 135), FVector(450, 8, 60), Bed);
		M.AddBox(FVector(102, 0, 145), FVector(8, 236, 85), Bed);
	}

	UStaticMesh* VehicleBody(EUnitKind Kind, bool bWreck)
	{
		return LowPoly::GetMesh(MeshName(TEXT("Body"), static_cast<int32>(Kind), bWreck ? 1 : 0), [&](FLowPoly& M)
		{
			const auto Pick = [bWreck](const FLinearColor& Fresh) { return bWreck ? Charred : Fresh; };
			const FLinearColor Glass = Pick(FLinearColor(0.03f, 0.05f, 0.07f));
			const FLinearColor Dark = Pick(FLinearColor(0.03f, 0.03f, 0.03f));
			const FLinearColor Lamp = Pick(FLinearColor(1.f, 0.85f, 0.5f, 0.7f));
			if (Kind == EUnitKind::Armor)
			{
				const FLinearColor Hull = Pick(FLinearColor(0.16f, 0.13f, 0.06f));
				M.AddBox(FVector(0, 0, 105), FVector(660, 230, 90), Hull);
				M.AddBox(FVector(325, 0, 110), FVector(90, 226, 60), Hull, FRotator(-40, 0, 0));
				for (const double Side : {-150.0, 150.0})
				{
					M.AddBox(FVector(0, Side, 55), FVector(640, 70, 100), Dark);
					M.AddBox(FVector(0, Side, 122), FVector(690, 76, 14), Hull);
				}
				return;
			}
			if (Kind == EUnitKind::Truck)
			{
				AddTruckShape(M, Pick(FLinearColor(0.10f, 0.14f, 0.05f)), Pick(FLinearColor(0.13f, 0.09f, 0.05f)), Glass, Dark);
				M.AddBox(FVector(337, 80, 120), FVector(4, 26, 20), Lamp);
				M.AddBox(FVector(337, -80, 120), FVector(4, 26, 20), Lamp);
				return;
			}
			const FLinearColor Paint = Pick(FLinearColor(0.62f, 0.55f, 0.42f));
			M.AddBox(FVector(0, 0, 72), FVector(540, 180, 40), Paint);
			M.AddBox(FVector(40, 0, 130), FVector(160, 172, 80), Paint);
			M.AddBox(FVector(44, 0, 146), FVector(164, 176, 34), Glass);
			M.AddBox(FVector(-155, 88, 108), FVector(220, 8, 40), Paint);
			M.AddBox(FVector(-155, -88, 108), FVector(220, 8, 40), Paint);
			M.AddBox(FVector(-266, 0, 108), FVector(8, 180, 40), Paint);
			M.AddBox(FVector(274, 0, 62), FVector(16, 184, 24), Dark);
			M.AddBox(FVector(272, 66, 90), FVector(4, 26, 16), Lamp);
			M.AddBox(FVector(272, -66, 90), FVector(4, 26, 16), Lamp);
		});
	}

	UStaticMesh* VehicleEngine(EUnitKind Kind, bool bWreck)
	{
		return LowPoly::GetMesh(MeshName(TEXT("Engine"), static_cast<int32>(Kind), bWreck ? 1 : 0), [&](FLowPoly& M)
		{
			if (Kind == EUnitKind::Armor)
			{
				M.AddBox(FVector(-240, 0, 156), FVector(170, 180, 16), bWreck ? Charred : FLinearColor(0.07f, 0.06f, 0.04f));
				M.AddBox(FVector(-335, 70, 120), FVector(24, 40, 30), Charred);
			}
			else if (Kind == EUnitKind::Truck)
			{
				M.AddBox(FVector(292, 0, 130), FVector(86, 200, 90), bWreck ? Charred : FLinearColor(0.10f, 0.14f, 0.05f));
			}
			else
			{
				M.AddBox(FVector(196, 0, 100), FVector(150, 172, 30), bWreck ? Charred : FLinearColor(0.62f, 0.55f, 0.42f));
			}
		});
	}

	UStaticMesh* VehicleTurret(EUnitKind Kind, bool bWreck)
	{
		return LowPoly::GetMesh(MeshName(TEXT("Turret"), static_cast<int32>(Kind), bWreck ? 1 : 0), [&](FLowPoly& M)
		{
			if (Kind == EUnitKind::Armor)
			{
				const FLinearColor Hull = bWreck ? Charred : FLinearColor(0.19f, 0.15f, 0.07f);
				M.AddBar(FVector(0, 0, 0), FVector(0, 0, 62), 130, 95, Hull, 8);
				M.AddBar(FVector(90, 0, 32), FVector(400, 0, 38), 13, 10, Hull);
				M.AddBar(FVector(-30, 40, 62), FVector(-30, 40, 76), 30, 26, Hull);
				return;
			}
			const FLinearColor Metal = bWreck ? Charred : GunMetal;
			M.AddBar(FVector(0, 0, 0), FVector(0, 0, 118), 9, 6, Metal);
			M.AddBox(FVector(10, 0, 128), FVector(90, 16, 20), Metal);
			M.AddBar(FVector(50, 0, 130), FVector(160, 0, 130), 5, 4, Metal);
			M.AddBox(FVector(42, 0, 130), FVector(5, 90, 60), Metal);
			if (!bWreck)
			{
				M.At = BigMan(FVector(-62, 0, 0));
				AddMan(M, GetManPaint(ETeam::Hostile, 0), ETeam::Hostile, 0);
			}
		});
	}

	UStaticMesh* Axle()
	{
		return LowPoly::GetMesh(TEXT("Unit_Axle"), [](FLowPoly& M)
		{
			const FLinearColor Rubber(0.02f, 0.02f, 0.02f), Rim(0.25f, 0.24f, 0.22f);
			for (const double Side : {-1.0, 1.0})
			{
				M.AddBar(FVector(0, Side * 74, 0), FVector(0, Side * 104, 0), 44, 44, Rubber, 8);
				M.AddBox(FVector(0, Side * 105, 0), FVector(34, 3, 34), Rim);
			}
		});
	}

	UStaticMesh* TruckRiders()
	{
		return LowPoly::GetMesh(TEXT("Unit_TruckRiders"), [](FLowPoly& M)
		{
			for (int32 Index = 0; Index < 6; ++Index)
			{
				const double Side = Index % 2 ? 60.0 : -60.0;
				// Feet under the bed: they look seated
				M.At = BigMan(FVector(-280.0 + (Index / 2) * 130.0, Side, 28.0), FRotator(0.0, Side > 0.0 ? -90.0 : 90.0, 0.0));
				AddMan(M, GetManPaint(ETeam::Hostile, Index), ETeam::Hostile, Index % 3);
			}
		});
	}

	UStaticMesh* PickupBody()
	{
		return LowPoly::GetMesh(TEXT("Unit_PickupBody"), [](FLowPoly& M)
		{
			const FLinearColor Glass(0.03f, 0.06f, 0.09f), Inside(0.015f, 0.015f, 0.015f);
			M.AddBox(FVector(0, 0, 170), FVector(560, 240, 210), PickupPaint);
			M.AddBox(FVector(-20, 0, 165), FVector(230, 246, 160), Inside);
			M.AddBox(FVector(340, 0, 140), FVector(170, 200, 140), PickupPaint);
			M.AddBox(FVector(330, 0, 215), FVector(130, 190, 80), Glass, FRotator(-25, 0, 0));
			M.AddBar(FVector(-270, 0, 215), FVector(-960, 0, 260), 85, 28, PickupPaint);
			M.AddBox(FVector(-950, 0, 320), FVector(90, 16, 170), PickupPaint, FRotator(20, 0, 0));
			M.AddBox(FVector(-900, 0, 265), FVector(80, 300, 12), PickupPaint);
			for (const double Side : {-135.0, 135.0})
			{
				M.AddBar(FVector(150, Side, 45), FVector(150, Side * 0.8, 90), 9, 9, Inside);
				M.AddBar(FVector(150, Side - 14, 34), FVector(150, Side + 14, 34), 34, 34, Inside, 8);
			}
			M.AddBar(FVector(-880, -14, 26), FVector(-880, 14, 26), 26, 26, Inside, 8);
			M.AddBar(FVector(-880, 0, 26), FVector(-900, 0, 250), 8, 8, Inside);
		});
	}

	UStaticMesh* PickupEngine()
	{
		return LowPoly::GetMesh(TEXT("Unit_PickupEngine"), [](FLowPoly& M)
		{
			M.AddBox(FVector(-40, 0, 300), FVector(330, 170, 60), PickupPaint);
			M.AddBar(FVector(-30, 0, 325), FVector(-30, 0, 372), 26, 18, GunMetal);
		});
	}

	UStaticMesh* PickupRotor()
	{
		return LowPoly::GetMesh(TEXT("Unit_PickupRotor"), [](FLowPoly& M)
		{
			M.AddBox(FVector::ZeroVector, FVector(1640, 40, 6), GunMetal);
			M.AddBox(FVector::ZeroVector, FVector(40, 1640, 6), GunMetal);
			M.AddBox(FVector::ZeroVector, FVector(80, 80, 20), GunMetal);
		});
	}

	UStaticMesh* PickupTailRotor()
	{
		return LowPoly::GetMesh(TEXT("Unit_PickupTailRotor"), [](FLowPoly& M)
		{
			M.AddBox(FVector::ZeroVector, FVector(320, 6, 22), GunMetal);
			M.AddBox(FVector::ZeroVector, FVector(22, 6, 320), GunMetal);
		});
	}

	UStaticMesh* Rocket()
	{
		return LowPoly::GetMesh(TEXT("Unit_Rocket"), [](FLowPoly& M)
		{
			M.AddBar(FVector(-50, 0, 0), FVector(20, 0, 0), 7, 7, GunMetal);
			M.AddBar(FVector(20, 0, 0), FVector(60, 0, 0), 14, 2, FLinearColor(0.05f, 0.09f, 0.03f));
			M.AddBar(FVector(-150, 0, 0), FVector(-50, 0, 0), 2, 16, FLinearColor(1.f, 0.55f, 0.15f, 0.f));
		});
	}

	UStaticMesh* Missile()
	{
		return LowPoly::GetMesh(TEXT("Unit_Missile"), [](FLowPoly& M)
		{
			M.AddBar(FVector(-80, 0, 0), FVector(100, 0, 0), 14, 14, FLinearColor(0.7f, 0.7f, 0.68f));
			M.AddBar(FVector(100, 0, 0), FVector(140, 0, 0), 14, 0, FLinearColor(0.3f, 0.05f, 0.03f));
			M.AddBox(FVector(-65, 0, 0), FVector(40, 90, 4), GunMetal);
			M.AddBox(FVector(-65, 0, 0), FVector(40, 4, 90), GunMetal);
			M.AddBar(FVector(-420, 0, 0), FVector(-80, 0, 0), 4, 42, FLinearColor(1.f, 0.7f, 0.3f, 0.f));
		});
	}

	UStaticMesh* SmokeBit()
	{
		return LowPoly::GetMesh(TEXT("Unit_SmokeBit"), [](FLowPoly& M)
		{
			M.AddBall(FVector::ZeroVector, FVector(50.0), FLinearColor(0.42f, 0.41f, 0.40f, 0.97f), 0.2, 7);
		});
	}

	UStaticMesh* FireBit()
	{
		return LowPoly::GetMesh(TEXT("Unit_FireBit"), [](FLowPoly& M)
		{
			M.AddBall(FVector::ZeroVector, FVector(50.0), FLinearColor(1.f, 0.42f, 0.08f, 0.1f), 0.25, 3);
		});
	}
}
