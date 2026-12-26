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
		const FLinearColor Skin(0.45f, 0.26f, 0.15f);
		if (Team == ETeam::Friendly)
		{
			// Blue-green, unlike anything in a desert town
			return {FLinearColor(0.04f, 0.13f, 0.14f), FLinearColor(0.05f, 0.12f, 0.12f), FLinearColor(0.03f, 0.10f, 0.12f), FLinearColor(0.02f, 0.05f, 0.06f), Skin};
		}
		if (Team == ETeam::Hostile)
		{
			// Always dark with a red scarf
			const FLinearColor Red(0.42f, 0.03f, 0.02f);
			switch (Look % 3)
			{
			case 0: return {FLinearColor(0.05f, 0.04f, 0.035f), FLinearColor(0.10f, 0.07f, 0.04f), Red, FLinearColor(0.10f, 0.06f, 0.03f), Skin};
			case 1: return {FLinearColor(0.16f, 0.05f, 0.03f), FLinearColor(0.03f, 0.03f, 0.03f), Red, FLinearColor(0.03f, 0.025f, 0.02f), Skin};
			default: return {FLinearColor(0.09f, 0.06f, 0.05f), FLinearColor(0.05f, 0.05f, 0.06f), Red, FLinearColor(0.14f, 0.09f, 0.04f), Skin};
			}
		}
		// Bright and without a vest
		const FLinearColor White(0.75f, 0.72f, 0.65f);
		switch (Look % 3)
		{
		case 0: return {White, White, White, White, Skin};
		case 1: return {FLinearColor(0.75f, 0.50f, 0.08f), FLinearColor(0.15f, 0.20f, 0.40f), FLinearColor(0.10f, 0.05f, 0.03f), FLinearColor(0.75f, 0.50f, 0.08f), Skin};
		default: return {FLinearColor(0.20f, 0.42f, 0.75f), White, FLinearColor(0.10f, 0.05f, 0.03f), FLinearColor(0.20f, 0.42f, 0.75f), Skin};
		}
	}

	static void AddTorso(FLowPoly& M, const FManPaint& P, ETeam Team)
	{
		M.AddBox(FVector(0, 0, 108), FVector(28, 50, 58), P.Shirt);
		M.AddBox(FVector(0, 0, 155), FVector(33, 33, 34), P.Skin);
		M.AddBox(FVector(17, -7, 157), FVector(1.5, 4, 5), GunMetal);
		M.AddBox(FVector(17, 7, 157), FVector(1.5, 4, 5), GunMetal);
		if (Team == ETeam::Civilian)
		{
			M.AddBox(FVector(-2, 0, 173), FVector(35, 36, 8), P.Hat);
			return;
		}
		M.AddBox(FVector(0, 0, 112), FVector(36, 54, 36), P.Vest);
		if (Team == ETeam::Friendly)
		{
			M.AddBox(FVector(-1, 0, 171), FVector(39, 39, 15), P.Hat);
			M.AddBox(FVector(-24, 0, 114), FVector(16, 38, 42), P.Trousers);
		}
		else
		{
			M.AddBox(FVector(-1, 0, 170), FVector(37, 37, 12), P.Hat);
			M.AddBox(FVector(0, 0, 141), FVector(37, 40, 9), P.Hat);
		}
	}

	static void AddLeg(FLowPoly& M, const FManPaint& P)
	{
		M.AddBox(FVector(0, 0, -34), FVector(24, 22, 68), P.Trousers);
		M.AddBox(FVector(4, 0, -74), FVector(33, 23, 12), BootBlack);
	}

	/** From the shoulders to a weapon held along +X. */
	static void AddArmsForward(FLowPoly& M, const FManPaint& P)
	{
		M.AddBox(FVector(18, 27, -10), FVector(44, 14, 14), P.Shirt, FRotator(-22, -14, 0));
		M.AddBox(FVector(26, -24, -10), FVector(58, 14, 14), P.Shirt, FRotator(-16, 32, 0));
		M.AddBox(FVector(38, 20, -18), FVector(10, 13, 13), P.Skin);
		M.AddBox(FVector(52, -4, -17), FVector(10, 13, 13), P.Skin);
	}

	static void AddRifle(FLowPoly& M)
	{
		M.AddBox(FVector(36, 16, -10), FVector(52, 7, 12), GunMetal);
		M.AddBox(FVector(78, 16, -8), FVector(36, 4, 4), GunMetal);
		M.AddBox(FVector(42, 16, -24), FVector(8, 5, 20), GunMetal, FRotator(-15, 0, 0));
	}

	static void AddMan(FLowPoly& M, const FManPaint& P, ETeam Team)
	{
		const FTransform Old = M.At;
		AddTorso(M, P, Team);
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

	UStaticMesh* Torso(ETeam Team, int32 Look)
	{
		return LowPoly::GetMesh(MeshName(TEXT("Torso"), static_cast<int32>(Team), Look % 3), [&](FLowPoly& M)
		{
			M.At = BigMan(FVector::ZeroVector);
			AddTorso(M, GetManPaint(Team, Look), Team);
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
				for (const double Side : {-32.0, 32.0})
				{
					M.AddBox(FVector(0, Side, -20), FVector(16, 14, 48), P.Shirt);
					M.AddBox(FVector(0, Side, -50), FVector(13, 12, 13), P.Skin);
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
				AddMan(M, GetManPaint(ETeam::Hostile, 0), ETeam::Hostile);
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
				AddMan(M, GetManPaint(ETeam::Hostile, Index), ETeam::Hostile);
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
