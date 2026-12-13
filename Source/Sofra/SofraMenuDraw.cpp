// Alp'in arayuz tasarimi (docs/ui): acilis ekrani, duraklatma, ayarlar paneli, oyun sonu ekrani, nisangah.
// Yerlesim 1920x1080 referansinda; Yukseklik/1080 ile olceklenir, yatayda ortalanir.
// Dokular /Game/Sofra/UI (Scripts/ui/import_ui.py); yuklenemeyen dokular icin duz renkli cizime dusulur.
#include "SofraGameMode.h"
#include "SofraDirector.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

DEFINE_LOG_CATEGORY_STATIC(LogSofra, Log, All);

namespace SofraUi
{
	enum ETex : int32
	{
		MainBg, EndBg, Logo, PausePanel, SettingsPanel,
		BtnNormal, BtnFocus, BtnPressed,
		SliderTrack, SliderFill, SliderThumb,
		AimIdle, AimTarget, AimHeld, AimPulse,
		Blackout,
		Count
	};
	static const TCHAR* const Names[Count] = {
		TEXT("T_Main_Background"), TEXT("T_End_Background"), TEXT("T_Logo"), TEXT("T_Pause_Panel"), TEXT("T_Settings_Panel"),
		TEXT("T_Button_normal"), TEXT("T_Button_focus"), TEXT("T_Button_pressed"),
		TEXT("T_Slider_Track"), TEXT("T_Slider_Fill"), TEXT("T_Slider_Thumb"),
		TEXT("T_Aim_idle"), TEXT("T_Aim_target"), TEXT("T_Aim_held"), TEXT("T_Aim_pulse"),
		TEXT("T_Blackout"),
	};

	// Tasarim renkleri: yazi #F3E6CF, panel #191314, odak #D8A376.
	static FLinearColor TextColor(float A = 1.f) { FLinearColor C(FColor(0xF3, 0xE6, 0xCF)); C.A = A; return C; }
	static FLinearColor PanelColor(float A = 1.f) { FLinearColor C(FColor(0x19, 0x13, 0x14)); C.A = A; return C; }
	static FLinearColor FocusColor(float A = 1.f) { FLinearColor C(FColor(0xD8, 0xA3, 0x76)); C.A = A; return C; }
	static FLinearColor LineColor(float A = 1.f) { FLinearColor C(FColor(0x5A, 0x4C, 0x48)); C.A = A; return C; }

	// Yerlesim (1920x1080 referans).
	constexpr float ButtonW = 370.f;
	constexpr float ButtonH = 64.f;
	constexpr float ButtonX = 775.f;
	constexpr int32 ButtonFont = 21;
	constexpr int32 TitleFont = 47; // Crimson Text (Georgia yerine): Roboto 40 ile ayni gorunur boy
	constexpr int32 LabelFont = 19;
	constexpr float SettingsTitleY = 334.f;
	// Tur 14: altinci satir (Parlaklik) icin satirlar biraz sikisti (424/62 -> 410/56); Geri yerinde.
	constexpr float SettingsRowY = 410.f;
	constexpr float SettingsRowStep = 56.f;
	constexpr float SettingsLabelX = 740.f;
	constexpr float SettingsControlX = 940.f;
	constexpr float SettingsControlW = 288.f;
	constexpr float SettingsBackY = 724.f;
}

using namespace SofraUi;

float ASofraHUD::UiS() const { return Canvas ? Canvas->ClipY / 1080.f : 1.f; }
float ASofraHUD::UiX(float X) const { return Canvas ? (Canvas->ClipX - 1920.f * UiS()) * 0.5f + X * UiS() : X; }
float ASofraHUD::UiY(float Y) const { return Y * UiS(); }

void ASofraHUD::EnsureUiTextures()
{
	if (bUiTried)
	{
		return;
	}
	bUiTried = true;
	UiTex.SetNum(Count);
	int32 Loaded = 0;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FString Path = FString::Printf(TEXT("/Game/Sofra/UI/%s.%s"), Names[Index], Names[Index]);
		UiTex[Index] = LoadObject<UTexture2D>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		Loaded += UiTex[Index] ? 1 : 0;
	}
	UE_LOG(LogSofra, Log, TEXT("UI dokulari: %d/%d yuklendi"), Loaded, static_cast<int32>(Count));
}

void ASofraHUD::DrawUiTex(int32 Index, float X, float Y, float W, float H, float Alpha, float V0, float V1)
{
	if (UiTex.IsValidIndex(Index) && UiTex[Index])
	{
		DrawTexture(UiTex[Index], X, Y, W, H, 0.f, V0, 1.f, V1 - V0, FLinearColor(1.f, 1.f, 1.f, Alpha), BLEND_Translucent);
	}
}

void ASofraHUD::DrawUiBackground(int32 Index, float Alpha)
{
	// Tam ekran, oran farkinda kirparak doldurur (16:10'da yanlar, 21:9'da ust/alt kirpilir).
	const float W = Canvas->ClipX;
	const float H = Canvas->ClipY;
	if (UiTex.IsValidIndex(Index) && UiTex[Index])
	{
		const float C = FMath::Max(W / 1920.f, H / 1080.f);
		DrawUiTex(Index, (W - 1920.f * C) * 0.5f, (H - 1080.f * C) * 0.5f, 1920.f * C, 1080.f * C, Alpha);
	}
	else
	{
		DrawRect(PanelColor(Alpha), 0.f, 0.f, W, H);
	}
}

void ASofraHUD::DrawUiPanel(int32 Index, float ExtraHeight)
{
	// Panel dokulari tam ekran: ortada panel, cevresi yari saydam karartma. 1920 genisligi ekrani
	// kaplamiyorsa (21:9) yanlar ayni karartmayla doldurulur.
	const float W = Canvas->ClipX;
	const float H = Canvas->ClipY;
	const float Left = UiX(0.f);
	const float Right = UiX(1920.f);
	const FLinearColor Dim(FLinearColor(FColor(9, 7, 7)).R, FLinearColor(FColor(9, 7, 7)).G, FLinearColor(FColor(9, 7, 7)).B, 165.f / 255.f);
	if (UiTex.IsValidIndex(Index) && UiTex[Index])
	{
		if (Left > 0.f) { DrawRect(Dim, 0.f, 0.f, Left, H); }
		if (Right < W) { DrawRect(Dim, Right, 0.f, W - Right, H); }
		DrawUiTex(Index, Left, 0.f, Right - Left, H);
		return;
	}
	// Duz cizim: karartma ve ince cerceveli panel.
	DrawRect(Dim, 0.f, 0.f, W, H);
	const bool bSettings = Index == SettingsPanel;
	const float PX = UiX(bSettings ? 513.f : 620.f);
	const float PY = UiY(bSettings ? 242.f : 262.f);
	const float PW = (bSettings ? 895.f : 681.f) * UiS();
	const float PH = ((bSettings ? 597.f : 557.f) + ExtraHeight) * UiS();
	DrawRect(PanelColor(1.f), PX, PY, PW, PH);
	const float T = FMath::Max(1.f, UiS());
	DrawRect(FocusColor(0.7f), PX, PY, PW, T);
	DrawRect(FocusColor(0.7f), PX, PY + PH - T, PW, T);
	DrawRect(FocusColor(0.7f), PX, PY, T, PH);
	DrawRect(FocusColor(0.7f), PX + PW - T, PY, T, PH);
}

void ASofraHUD::DrawUiDiamond(float CX, float CY, float Radius, const FLinearColor& Color)
{
	const float T = FMath::Max(1.f, UiS() * 1.2f);
	DrawLine(CX - Radius, CY, CX, CY - Radius, Color, T);
	DrawLine(CX, CY - Radius, CX + Radius, CY, Color, T);
	DrawLine(CX + Radius, CY, CX, CY + Radius, Color, T);
	DrawLine(CX, CY + Radius, CX - Radius, CY, Color, T);
}

void ASofraHUD::DrawUiButton(const FString& Label, const TCHAR* Name, float X, float Y, bool bFocus)
{
	const float S = UiS();
	const float L = UiX(X);
	const float T = UiY(Y);
	const float W = ButtonW * S;
	const float H = ButtonH * S;

	// Basili: fare sol tusu dugmenin ustunde basili ya da odakli dugmede Enter/Bosluk basili.
	bool bPressed = false;
	if (const APlayerController* PC = GetOwningPlayerController())
	{
		float MX = 0.f;
		float MY = 0.f;
		const bool bMouseIn = PC->GetMousePosition(MX, MY) && MX >= L && MX <= L + W && MY >= T && MY <= T + H;
		bPressed = (bMouseIn && PC->IsInputKeyDown(EKeys::LeftMouseButton))
			|| (bFocus && (PC->IsInputKeyDown(EKeys::Enter) || PC->IsInputKeyDown(EKeys::SpaceBar)));
	}
	const int32 Tex = bPressed ? BtnPressed : (bFocus ? BtnFocus : BtnNormal);
	if (UiTex.IsValidIndex(Tex) && UiTex[Tex])
	{
		DrawUiTex(Tex, L, T, W, H);
	}
	else
	{
		DrawRect(bFocus ? FLinearColor(FColor(57, 37, 29)) : PanelColor(1.f), L, T, W, H);
		const float B = FMath::Max(1.f, S);
		const FLinearColor Edge = bFocus ? FocusColor(1.f) : LineColor(1.f);
		DrawRect(Edge, L, T, W, B);
		DrawRect(Edge, L, T + H - B, W, B);
		DrawRect(Edge, L, T, B, H);
		DrawRect(Edge, L + W - B, T, B, H);
		if (bFocus) { DrawUiDiamond(L + 27.f * S, T + H * 0.5f, 5.f * S, FocusColor(1.f)); }
	}
	DrawMenuText(Label, L + W * 0.5f, T + H * 0.5f, FMath::RoundToInt32(ButtonFont * S), TextColor(1.f), 0, false, false);

	FMenuHitRow Hit;
	Hit.Left = L;
	Hit.Right = L + W;
	Hit.Top = T;
	Hit.Bottom = T + H;
	Hit.Kind = 0;
	Hit.Name = Name;
	MenuHitRows.Add(Hit);
}

void ASofraHUD::LogMenuLayout(const TCHAR* Screen)
{
	const FString Key = FString::Printf(TEXT("%s %.0fx%.0f"), Screen, Canvas->ClipX, Canvas->ClipY);
	if (Key == LastLayoutKey)
	{
		return;
	}
	LastLayoutKey = Key;
	// Gercek girdi testi koordinati buradan okur: her oge sol-ust x,y ve genislik/yukseklik (piksel).
	FString Rows;
	FString Centers;
	for (const FMenuHitRow& Row : MenuHitRows)
	{
		Rows += FString::Printf(TEXT(" %s=%.0f,%.0f,%.0f,%.0f"), *Row.Name, Row.Left, Row.Top, Row.Right - Row.Left, Row.Bottom - Row.Top);
		if (Row.Kind == 1)
		{
			Rows += FString::Printf(TEXT(" %s_iz=%.0f,%.0f,%.0f,%.0f"), *Row.Name, Row.TrackLeft, (Row.Top + Row.Bottom) * 0.5f - 9.f * UiS(), Row.TrackRight - Row.TrackLeft, 18.f * UiS());
		}
		for (int32 Opt = 0; Row.Kind == 2 && Opt < Row.OptionCount; ++Opt)
		{
			Rows += FString::Printf(TEXT(" %s_%d=%.0f,%.0f,%.0f,%.0f"), *Row.Name, Opt, Row.OptionLeft[Opt], (Row.Top + Row.Bottom) * 0.5f - 23.f * UiS(), Row.OptionRight[Opt] - Row.OptionLeft[Opt], 46.f * UiS());
		}
		Centers += FString::Printf(TEXT(" [%.0f %.0f]"), (Row.Left + Row.Right) * 0.5f, (Row.Top + Row.Bottom) * 0.5f);
	}
	UE_LOG(LogSofra, Log, TEXT("Menu duzeni: %s%s"), *Key, *Rows);
	static const bool bLogRows = FParse::Param(FCommandLine::Get(), TEXT("SofraInputLog"));
	if (bLogRows && MenuHitRows.Num() > 0)
	{
		// Eski bicim: ilk satirin adi buyuk harfle (DEVAM, BASLA) - real_input_test.ps1 buna bakar.
		UE_LOG(LogTemp, Log, TEXT("GIRDI menu satirlari (%s, ekran %.0fx%.0f):%s"), *MenuHitRows[0].Name.ToUpper(), Canvas->ClipX, Canvas->ClipY, *Centers);
	}
}

void ASofraHUD::DrawTitleMenu(const ASofraDirector* D)
{
	if (!Canvas || !D)
	{
		return;
	}
	EnsureUiTextures();
	MenuHitRows.Reset();
	// Arkada canli sahne cizilmeye devam eder; zemin tam opak (88% denendi: sahne ve misafirler
	// belirgin seziliyor, cerceveyi bozuyordu).
	DrawUiBackground(MainBg, 1.f);
	if (D->IsTitleSettings())
	{
		DrawSettingsPanel(D);
		LogMenuLayout(TEXT("acilis_ayarlar"));
		return;
	}
	const float S = UiS();
	if (UiTex.IsValidIndex(Logo) && UiTex[Logo])
	{
		DrawUiTex(Logo, UiX(600.f), UiY(304.f), 720.f * S, 220.f * S);
	}
	else
	{
		DrawMenuText(TEXT("SOFRA"), UiX(960.f), UiY(390.f), FMath::RoundToInt32(74.f * S), TextColor(1.f), 0, false, false, FontSerifBold);
	}
	const int32 Sel = D->GetTitleSelection();
	DrawUiButton(TEXT("Ba\u015Fla"), TEXT("basla"), ButtonX, 532.f, Sel == 0);
	DrawUiButton(TEXT("Ayarlar"), TEXT("ayarlar"), ButtonX, 610.f, Sel == 1);
	DrawUiButton(TEXT("\u00C7\u0131k"), TEXT("cik"), ButtonX, 688.f, Sel == 2);
	LogMenuLayout(TEXT("acilis"));
}

void ASofraHUD::DrawPauseMenu(const ASofraDirector* D)
{
	if (!Canvas || !D)
	{
		return;
	}
	EnsureUiTextures();
	MenuHitRows.Reset();
	if (D->IsSettingsOpen())
	{
		DrawSettingsPanel(D);
		LogMenuLayout(TEXT("duraklatma_ayarlar"));
		return;
	}
	const float S = UiS();
	DrawUiPanel(PausePanel, 0.f);
	DrawMenuText(TEXT("Duraklat\u0131ld\u0131"), UiX(960.f), UiY(370.f), FMath::RoundToInt32(TitleFont * S), TextColor(1.f), 0, false, false, FontSerif);
	const int32 Sel = D->GetPauseSelection();
	DrawUiButton(TEXT("Devam et"), TEXT("devam"), ButtonX, 456.f, Sel == 0);
	DrawUiButton(TEXT("Ayarlar"), TEXT("ayarlar"), ButtonX, 534.f, Sel == 1);
	DrawUiButton(TEXT("Ba\u015Ftan ba\u015Fla"), TEXT("bastan"), ButtonX, 612.f, Sel == 2);
	DrawUiButton(TEXT("Ana men\u00FC"), TEXT("ana_menu"), ButtonX, 690.f, Sel == 3);
	LogMenuLayout(TEXT("duraklatma"));
}

void ASofraHUD::DrawSettingsPanel(const ASofraDirector* D)
{
	const float S = UiS();
	DrawUiPanel(SettingsPanel, 0.f);
	DrawMenuText(TEXT("Ayarlar"), UiX(960.f), UiY(SettingsTitleY), FMath::RoundToInt32(TitleFont * S), TextColor(1.f), 0, false, false, FontSerif);

	const int32 Sel = D->GetSettingsSelection();
	const int32 LabelSize = FMath::RoundToInt32(LabelFont * S);
	const int32 SmallSize = FMath::RoundToInt32(16.f * S);
	struct FRowDef { const TCHAR* Label; const TCHAR* Name; int32 Kind; };
	static const FRowDef Rows[6] = {
		{ TEXT("Ses seviyesi"), TEXT("ses"), 1 },
		{ TEXT("Fare hassasiyeti"), TEXT("fare"), 1 },
		{ TEXT("Grafik"), TEXT("grafik"), 2 },
		{ TEXT("Y ekseni"), TEXT("y_ekseni"), 2 },
		{ TEXT("FPS g\u00F6stergesi"), TEXT("fps"), 2 },
		{ TEXT("Parlakl\u0131k"), TEXT("parlaklik"), 1 },
	};
	for (int32 Row = 0; Row < 6; ++Row)
	{
		const float CY = UiY(SettingsRowY + Row * SettingsRowStep);
		const bool bFocus = Sel == Row;
		if (bFocus)
		{
			DrawUiDiamond(UiX(622.f), CY, 5.f * S, FocusColor(1.f));
		}
		DrawMenuText(Rows[Row].Label, UiX(SettingsLabelX), CY, LabelSize, bFocus ? FocusColor(1.f) : TextColor(0.92f), 0, false, false);

		FMenuHitRow Hit;
		Hit.Left = UiX(600.f);
		Hit.Right = UiX(1320.f);
		Hit.Top = CY - 28.f * S;
		Hit.Bottom = CY + 28.f * S;
		Hit.Kind = Rows[Row].Kind;
		Hit.Name = Rows[Row].Name;
		const float TrackL = UiX(SettingsControlX);
		const float TrackW = SettingsControlW * S;
		if (Hit.Kind == 1)
		{
			// Kaydirici: ses 0-100 (10'luk), fare hassasiyeti 0.3-2.5 (onda bir).
			const bool bVolume = Row == 0;
			const bool bBright = Row == 5;
			Hit.MinValue = bVolume || bBright ? 0 : 3;
			Hit.MaxValue = bVolume ? 100 : (bBright ? ASofraDirector::BrightnessMaxStep : 25);
			Hit.Step = bVolume ? 10 : 1;
			const int32 Value = bVolume ? D->GetVolumePercent() : (bBright ? D->GetBrightnessStep() : FMath::RoundToInt32(D->GetMouseSpeed() * 10.f));
			const float T = FMath::Clamp(float(Value - Hit.MinValue) / float(Hit.MaxValue - Hit.MinValue), 0.f, 1.f);
			const float TrackTop = CY - 6.f * S;
			if (UiTex.IsValidIndex(SliderTrack) && UiTex[SliderTrack] && UiTex[SliderFill] && UiTex[SliderThumb])
			{
				DrawUiTex(SliderTrack, TrackL, TrackTop, TrackW, 12.f * S);
				if (T > 0.f)
				{
					DrawTexture(UiTex[SliderFill], TrackL, TrackTop, TrackW * T, 12.f * S, 0.f, 0.f, T, 1.f, FLinearColor::White, BLEND_Translucent);
				}
				const float Thumb = (bFocus ? 22.f : 18.f) * S;
				DrawUiTex(SliderThumb, TrackL + TrackW * T - Thumb * 0.5f, CY - Thumb * 0.5f, Thumb, Thumb);
			}
			else
			{
				DrawRect(LineColor(1.f), TrackL, CY - 1.f * S, TrackW, FMath::Max(2.f * S, 1.f));
				DrawRect(FocusColor(1.f), TrackL, CY - 1.5f * S, TrackW * T, FMath::Max(3.f * S, 1.f));
				const float Thumb = (bFocus ? 20.f : 16.f) * S;
				DrawRect(FocusColor(1.f), TrackL + TrackW * T - Thumb * 0.5f, CY - Thumb * 0.5f, Thumb, Thumb);
			}
			const FString ValueText = bVolume ? FString::Printf(TEXT("%d"), Value)
				: (bBright ? FString::Printf(TEXT("%+.1f"), D->GetBrightnessEV()) : FString::Printf(TEXT("%.1f"), Value * 0.1f));
			DrawMenuText(ValueText, UiX(1252.f), CY, SmallSize, bFocus ? FocusColor(1.f) : TextColor(0.75f), -1, false, false);
			Hit.TrackLeft = TrackL;
			Hit.TrackRight = TrackL + TrackW;
		}
		else
		{
			// Secenek dugmeleri: secili olan odak rengi cerceve ve koyu bakir zemin.
			const TCHAR* const QualityLabels[3] = { TEXT("D\u00FC\u015F\u00FCk"), TEXT("Orta"), TEXT("Y\u00FCksek") };
			const TCHAR* const InvertLabels[2] = { TEXT("Normal"), TEXT("Ters") };
			const TCHAR* const FpsLabels[2] = { TEXT("Kapal\u0131"), TEXT("A\u00E7\u0131k") };
			const TCHAR* const* Labels = Row == 2 ? QualityLabels : (Row == 3 ? InvertLabels : FpsLabels);
			const int32 Count = Row == 2 ? 3 : 2;
			const int32 Current = Row == 2 ? D->GetQualityLevel() : (Row == 3 ? (D->GetInvertY() ? 1 : 0) : (D->GetShowFps() ? 1 : 0));
			const float Gap = (Count == 3 ? 12.f : 28.f) * S;
			const float OptW = (TrackW - Gap * (Count - 1)) / Count;
			const float OptH = 46.f * S;
			const float B = FMath::Max(1.f, S);
			Hit.OptionCount = Count;
			for (int32 Opt = 0; Opt < Count; ++Opt)
			{
				const float OL = TrackL + Opt * (OptW + Gap);
				const float OT = CY - OptH * 0.5f;
				const bool bOn = Opt == Current;
				// 03_Ayarlar: secili secenek dolgusuz, krem ince cerceve + baklava; digerleri bakir cerceve.
				DrawRect(PanelColor(1.f), OL, OT, OptW, OptH);
				const FLinearColor Edge = bOn ? TextColor(0.95f) : LineColor(1.f);
				DrawRect(Edge, OL, OT, OptW, B);
				DrawRect(Edge, OL, OT + OptH - B, OptW, B);
				DrawRect(Edge, OL, OT, B, OptH);
				DrawRect(Edge, OL + OptW - B, OT, B, OptH);
				float TextX = OL + OptW * 0.5f;
				if (bOn && Count == 2)
				{
					DrawUiDiamond(OL + 17.f * S, CY, 4.f * S, FocusColor(1.f));
					TextX += 4.f * S;
				}
				DrawMenuText(Labels[Opt], TextX, CY, FMath::RoundToInt32((Count == 3 ? 15.f : 17.f) * S), bOn ? TextColor(1.f) : TextColor(0.70f), 0, false, false);
				Hit.OptionLeft[Opt] = OL;
				Hit.OptionRight[Opt] = OL + OptW;
			}
		}
		MenuHitRows.Add(Hit);
	}
	DrawUiButton(TEXT("Geri"), TEXT("geri"), ButtonX, SettingsBackY, Sel == 6);
}

void ASofraHUD::DrawEndScreen(const ASofraDirector* D)
{
	if (!Canvas || !D)
	{
		return;
	}
	EnsureUiTextures();
	MenuHitRows.Reset();
	const float Alpha = D->GetCreditsAlpha();
	if (Alpha <= 0.01f)
	{
		return;
	}
	const float S = UiS();
	// Zemin tam opak (alpha ile belirir), logo, tek dugme, altinda ekip adlari (jenerik metni).
	DrawUiBackground(EndBg, Alpha);
	if (UiTex.IsValidIndex(Logo) && UiTex[Logo])
	{
		DrawUiTex(Logo, UiX(600.f), UiY(558.f), 720.f * S, 220.f * S, Alpha);
	}
	else
	{
		DrawMenuText(TEXT("SOFRA"), UiX(960.f), UiY(640.f), FMath::RoundToInt32(74.f * S), TextColor(Alpha), 0, false, false, FontSerifBold);
	}
	if (Alpha < 0.6f)
	{
		return;
	}
	DrawUiButton(TEXT("Ana men\u00FC"), TEXT("ana_menu"), ButtonX, 770.f, true);
	const FString& Sub = D->GetCardSub();
	if (!Sub.IsEmpty())
	{
		CreditsText = Sub;
	}
	TArray<FString> Lines;
	CreditsText.ParseIntoArrayLines(Lines, true);
	for (int32 Line = 0; Line < Lines.Num(); ++Line)
	{
		DrawMenuText(Lines[Line], UiX(960.f), UiY(878.f + Line * 32.f), FMath::RoundToInt32(15.f * S), TextColor(0.62f), 0, false, false);
	}
	LogMenuLayout(TEXT("oyun_sonu"));
}

bool ASofraHUD::DrawUiAim(const ASofraDirector* D, bool bRing)
{
	EnsureUiTextures();
	if (!UiTex.IsValidIndex(AimTarget) || !UiTex[AimIdle] || !UiTex[AimTarget])
	{
		return false;
	}
	if (D && D->IsMenuOpen())
	{
		return true;
	}
	// Menu kapali: bir sonraki acilista 'Menu duzeni' yeniden loglansin.
	LastLayoutKey.Reset();
	// 64x64 dokular ekran ortasinda; 720p'de cok kuculmesin.
	const float Size = 64.f * FMath::Max(UiS(), 0.75f);
	const float X = Canvas->ClipX * 0.5f - Size * 0.5f;
	const float Y = Canvas->ClipY * 0.5f - Size * 0.5f;
	const double Now = FPlatformTime::Seconds();
	// Atim yalniz gercek basarili el isinde (lokma yendi), her tikta degil; kare dusse de kacmaz.
	if (D && D->GetHandSuccessTime() + 0.16 > AimPulseUntil + 0.001)
	{
		AimPulseUntil = D->GetHandSuccessTime() + 0.16;
	}
	const bool bHeld = D && D->HasHeldItem() && UiTex[AimHeld];
	const int32 Main = bRing ? AimTarget : AimIdle;
	// Parlak mum isiginda kaybolmasin: once dort yone kaydirilmis koyu kopya (ince golge cerceve).
	const float O = FMath::Max(1.f, 1.5f * UiS());
	const FVector2D Offsets[4] = { FVector2D(O, 0.f), FVector2D(-O, 0.f), FVector2D(0.f, O), FVector2D(0.f, -O) };
	for (const FVector2D& Off : Offsets)
	{
		if (bHeld) { DrawTexture(UiTex[AimHeld], X + Off.X, Y + Off.Y, Size, Size, 0.f, 0.f, 1.f, 1.f, FLinearColor(0.f, 0.f, 0.f, 0.55f), BLEND_Translucent); }
		DrawTexture(UiTex[Main], X + Off.X, Y + Off.Y, Size, Size, 0.f, 0.f, 1.f, 1.f, FLinearColor(0.f, 0.f, 0.f, 0.55f), BLEND_Translucent);
	}
	if (bHeld)
	{
		DrawUiTex(AimHeld, X, Y, Size, Size);
	}
	DrawUiTex(Main, X, Y, Size, Size);
	if (Now < AimPulseUntil && UiTex[AimPulse])
	{
		DrawUiTex(AimPulse, X, Y, Size, Size, static_cast<float>((AimPulseUntil - Now) / 0.16));
	}
	return true;
}

void ASofraHUD::UpdateSliderDrag(ASofraDirector* D)
{
	const APlayerController* PC = GetOwningPlayerController();
	if (DragRow < 0 || !PC || !D->IsSettingsOpen() || !MenuHitRows.IsValidIndex(DragRow) || !PC->IsInputKeyDown(EKeys::LeftMouseButton))
	{
		DragRow = -1;
		return;
	}
	float MX = 0.f;
	float MY = 0.f;
	if (!PC->GetMousePosition(MX, MY))
	{
		return;
	}
	const FMenuHitRow& Row = MenuHitRows[DragRow];
	const float T = FMath::Clamp((MX - Row.TrackLeft) / FMath::Max(Row.TrackRight - Row.TrackLeft, 1.f), 0.f, 1.f);
	const int32 Steps = (Row.MaxValue - Row.MinValue) / FMath::Max(Row.Step, 1);
	D->SetSettingsRowValue(DragRow, Row.MinValue + FMath::RoundToInt32(T * Steps) * Row.Step);
}

void ASofraHUD::UpdateMenuMouseHover(ASofraDirector* D)
{
	if (!D || !D->IsMenuOpen() || MenuHitRows.Num() == 0)
	{
		return;
	}
	UpdateSliderDrag(D);
	const APlayerController* PC = GetOwningPlayerController();
	float MX = 0.f;
	float MY = 0.f;
	if (!PC || !PC->GetMousePosition(MX, MY))
	{
		return;
	}
	if (!bHasMenuMouse)
	{
		LastMenuMouseX = MX;
		LastMenuMouseY = MY;
		bHasMenuMouse = true;
		return;
	}
	// Fare oynamadiysa klavye secimini ezme.
	if (FMath::Abs(MX - LastMenuMouseX) < 0.5f && FMath::Abs(MY - LastMenuMouseY) < 0.5f)
	{
		return;
	}
	LastMenuMouseX = MX;
	LastMenuMouseY = MY;
	if (DragRow >= 0)
	{
		return;
	}
	for (int32 Index = 0; Index < MenuHitRows.Num(); ++Index)
	{
		const FMenuHitRow& Row = MenuHitRows[Index];
		if (MX >= Row.Left && MX <= Row.Right && MY >= Row.Top && MY <= Row.Bottom)
		{
			D->SetMenuSelection(Index);
			break;
		}
	}
}

void ASofraHUD::HandleMenuClick(ASofraDirector* D)
{
	if (!D || !D->IsMenuOpen() || MenuHitRows.Num() == 0)
	{
		return;
	}
	const APlayerController* PC = GetOwningPlayerController();
	float MX = 0.f;
	float MY = 0.f;
	if (!PC || !PC->GetMousePosition(MX, MY))
	{
		return;
	}
	for (int32 Index = 0; Index < MenuHitRows.Num(); ++Index)
	{
		const FMenuHitRow& Row = MenuHitRows[Index];
		if (MX < Row.Left || MX > Row.Right || MY < Row.Top || MY > Row.Bottom)
		{
			continue;
		}
		D->SetMenuSelection(Index);
		if (Row.Kind == 1)
		{
			// Kaydirici: iz (ve biraz cevresi) tiklaninca deger oraya atlar, basili tutulursa surukler.
			const float Pad = 14.f * UiS();
			if (MX >= Row.TrackLeft - Pad && MX <= Row.TrackRight + Pad)
			{
				DragRow = Index;
				UpdateSliderDrag(D);
			}
		}
		else if (Row.Kind == 2)
		{
			for (int32 Opt = 0; Opt < Row.OptionCount; ++Opt)
			{
				if (MX >= Row.OptionLeft[Opt] && MX <= Row.OptionRight[Opt])
				{
					D->SetSettingsRowValue(Index, Opt);
					break;
				}
			}
		}
		else
		{
			D->PauseMenuSelect();
		}
		break;
	}
}
