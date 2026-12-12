# Rig ve animasyon planı (Enes)

`docs/GOREVLER.md` içindeki 3. maddenin uygulama planı. Kodda (`SofraGuest`, `SofraMasked`, `SofraDirector`) şu an ne olduğuna bakılarak yazıldı; gerçek el ve kaftan kolu modellerinin koda bağlandığı commit'ten ("origin/main birlestirildi: ekibin gercek el ve kol modelleri...") sonra güncellendi.

## Güncel durum: iskeletli misafir (dal `animasyon/iskeletli-misafir`)

Aşağıdaki plan aşıldı: misafirin kendi gövdesi iskelete bağlandı ve kemikler doğrudan koddan sürülüyor.
Anim Blueprint ve Mixamo klipleri gerekmedi.

- **Rig:** `Scripts/rig/rig_guest.py` (Blender 5.0) `Misafir_Govde` modelini 175 cm'ye ölçekler, ~12k üçgene indirir,
  Mixamo adlı 20 kemiğe (kalça, 3 omurga, boyun, kafa, köprücük, kol, ön kol, el, bacaklar) bağlar ve
  `Content/Sofra/Characters/Guest/SK_Misafir/SK_Misafir.fbx` çıkarır. Kaynak: `Art/Rig/Misafir_Rig.blend`.
- **Unreal'a alma:** `Scripts\run_import_guest_rig.bat` → `SK_Misafir`, `SK_Misafir_Skeleton`, `MI_SK_Misafir`,
  `M_Sofra_Skin` (M_Sofra_Prop'un skeletal mesh kullanımı açık kopyası).
- **Kod (`SofraGuest`):** `SK_Misafir` varsa `UPoseableMeshComponent` ile çizilir, eski gövde/kol/el parçaları gizlenir:
  - Oturuş (uyluk öne, baldır aşağı), nefes.
  - Uzak hedefe (tabak, kadeh) gövde kalçadan öne eğilir; kollar modelde kısa (omuz–avuç ~49 cm).
  - Kollar iki kemikli IK: dirsek dışa ve aşağı bükülür, köprücük el kalkınca kalkar.
  - Lokma ağza giderken bilek bükülür, avuç yüze döner.
  - Bakış: kafa tamamını, boyun yarısını, omurga bir kısmını alır; maske kafa eklemine bağlı.
  - Mesh yoksa eski hal aynen çalışır.
- **Test:** `Scripts\run_shot_test.bat -SofraShotEat` yeme anını da görüntüler (`Saved/Shots/0_yeme_*.png`).
- **Maskeli (`SofraMasked`):** aynı rig betiği `Maskeli_Govde`'yi 200 cm'ye ölçekleyip `SK_Maskeli` çıkarır
  (`set SOFRA_RIG_HEIGHT=2.0`, `set SOFRA_RIG_NAME=SK_Maskeli`; kaynak `Art/Rig/Maskeli_Rig.blend`).
  Kemik sürme ortak yardımcıda: `FSofraSkeleton` (`SofraSkeleton.h/.cpp`).
  - Yürürken adım atar: uyluk ±24°, öne salınan bacakta diz bükülür, kalça her adımda iner, kalça ve omuzlar ters döner.
  - Kollar yanda asılı, adımların tersine sallanır; gövde hafif kambur, nefes alır.
  - Kafa oyuncuyu yavaşça izler (boyun yarısını alır); maske kafa kemiğine bağlı.
  - Uzun soluk el masaya uzanırken kol dirsekten kırılır: iskeletin sağ üst kolu omuzdan dışa ve yukarı kalkar,
    uzun ön kol dirsekten masaya iner (iskeletin kendi ön kolu ve eli dirsekte toplanır).
  - Test: `Scripts\run_shot_test.bat -SofraShotMasked` (`Saved/Shots/0_maskeli_*.png`).

## Kodun bugün yaptığı

- Misafir: Tripo gövdesi (`SM_Misafir_Govde`, kırpılmış) + `HeadPivot` altında ayrı dönen kafa ve maske + kodla oynayan **iki el ve iki kol**. İskelet yok.
- **Kollar ve eller artık gerçek modeller** (`El_Sag`, `El_Sol`, misafirde `Kol_Kirmizi`, maskelide `Kol_Koyu`; bkz. `docs/MODELLER.md`). Kod eli hedefe götürür, kaftan kolunu omuzdan (`ShoulderRight` = 4, ±17, 99 cm) bileğe uzatır, eli içe döndürür, lokma ve kaşığı avuç ortasındaki tutma çerçevesine bağlar. Model yüklenemezse küre el ve silindir kollarla iki kemikli IK (üst kol 35, ön kol 34 cm, dirsek dışa ve aşağı) devreye girer.
- Kafayı kod döndürüyor (`ASofraGuest::Tick`):
  - `SetStaring`: oyuncuya döner (hızlı, ani). Uyarı ve ihlal anı.
  - `SetBowing`: başını öne eğer, eller kucağa.
  - `SetEating`: tabağa eğilip kalkar.
  - `SetWatchTarget`: bir aktöre bakar (yaşlıya, kadehe, tuzu verene).
  - `Nod`: kısa baş sallama (onay).
- **Elleri de kod oynatıyor** (`ASofraGuest::TickHands`). Her elin bir hedefi var, el oraya yumuşakça kayar, kol boyu (`ArmReach`) aşılmaz:
  - Hazır pozlar (`ESofraHandPose`, misafire göre yerel, cm): `Table` (50, ±13, 79), `Lap` (30, ±11, 62), `Plate` (63, ±6, 82), `Mouth` (19, ±5,5, 98), `Center` (46, ±4, 92), `Raise` (40, ±16, 124), `PourSide` (4, ±54, 104).
  - Yerken sağ el döngüde `Plate` → `Mouth` arasında gider gelir (`EatPeriod` ~2,4–2,6 sn). `SetEatLeft(true)` ile sol elle yer (yalancı misafir, çift can sonrası).
  - `SetHandWorld`: eli dünyada bir noktaya uzatır (çan, yaşlıyı işaret, tuzu verip alma, kadehi tutma).
  - `GetHandLocation(bRight)`: elin o anki dünya konumu (kaftan kolu ve el modeli buraya bağlı).
  - `SetFrozen` / bakarken: eller olduğu yerde donar.
- Kadeh, tuz ve çan gibi eşyaları kod taşıyor (`MoveProp`), el de aynı noktaya gidiyor.
  - Kadeh: 0,8 sn'de kalkar, yaşlı önce, diğerleri 0,5–0,9 sn gecikmeyle; `ToastHold` = 3 sn havada; sonra `PourSide` ile yana döker.
  - Tuz: her `SaltHopInterval` = 1,1 sn'de bir sonraki misafire geçer; veren sağ elle, alan sol elle tutar.
- Maskeli (`ASofraMasked`): yolda `WalkSpeed` = **170 cm/sn** yürür, durduğu noktalarda `PauseSeconds` = **5,5 sn** bekleyip oyuncuya döner. Oyuncunun ensesinde (`ReachAt`) uzun koluyla masaya, `HandTarget` noktasına elini koyar (`IsReaching`). Her ihlalde hızlanır ve yaklaşır (`ComeCloser`). İhlalde durur (`SetHalted`); kural bozan misafirin arkasında durup ona döner (`HoldFor`).
- Çanı bir misafir eliyle sallıyor (`SetHandWorld` + titreme). Çan animasyonu gerekmez.

## Yaklaşım: gövde iskeletten, kollar ve eller koddan

Kollar ve eller kodda gerçek modellerle zaten çalışıyor; kod her eli her karede doğru yere götürüyor ve süreler buna göre ayarlı. Bu yüzden iskelet **sadece gövdeyi** canlandırır:

1. **İskelet gövdeyi oynatır:** oturuş, nefes, omuz düşüşü, sırtın kapanması; maskelide yürüme ve duruş.
2. **Kollar ve eller kodda kalır.** Mixamo iskeletinin kolları gizlenir (`HideBoneByName` ile `mixamorig:LeftArm` / `mixamorig:RightArm`, ya da figür kollarsız rig edilir). Kaftan kolu ve el modeli kodun omuz noktasından çıkmaya devam eder. Kadeh kaldırma, yere dökme, tuz uzatma, çan, işaret etme ve yeme bunun içinde; **ayrı animasyon yapılmaz.**
3. **Omuz uyumu tek kritik nokta.** Animasyon omzu oynattığında kaftan kolu gövdeden kopmasın diye kod omuz noktasını sabit `ShoulderRight` yerine iskeletin omuz kemiğinden (`mixamorig:RightShoulder` / `LeftShoulder`, ya da oraya eklenen bir soket) okumalı. Bu yapılana kadar gövde animasyonlarında omuz hareketi küçük tutulmalı.
4. **Kafa:** kodun hesapladığı bakış, Anim Blueprint'in sonunda `Transform (Modify) Bone` ile `mixamorig:Head` kemiğine (gerekirse yarısı `mixamorig:Neck`) uygulanır. Animasyonda kafa ve boyun sabit kalsın.
5. **Hepsi yerinde (in place), root motion yok.** Maskeliyi kod yürütüyor.

İskelet kollarını da IK ile `GetHandLocation` hedefine götürmek mümkün, ama kodun kol ve el modellerinin işini tekrarlar ve omuz-el uyumunu iki yerde tutmayı gerektirir. Kol modelleri yetmezse sonraya kalsın.

## Mixamo'dan indirilenler

Klasör: `Content/Sofra/Characters/Guest/Mixamo/` (ham FBX, Unreal'a henüz alınmadı). Hepsi Y Bot iskeletinde; FBX Binary, 30 fps, animasyonlar Without Skin.

| Dosya | Mixamo'daki adı | Ne için | Not |
|---|---|---|---|
| `SK_Guest_YBot.fbx` | Y Bot (With Skin, T-pose) | Geçici iskelet ve figür | Efe'nin figürü rig edilene kadar |
| `A_Sit_Idle.fbx` | Sitting Idle ("Sitting With Breathing Idle") | Varsayılan oturuş | Döngü, hafif nefes |
| `A_Sit_Idle_Table.fbx` | Seated Idle ("Hands On A Table") | Alternatif oturuş | Sofraya daha uygun; kollar koddan geleceği için gövde duruşuna göre seçilsin |
| `A_Sit_Bow.fbx` | Sitting Idle ("Hands Resting On Thighs") | `SetBowing(true)` | Sırt ve omuz; başı kod eğiyor. Gerekirse Unreal'da omuzlar biraz daha düşürülür |
| `A_Sit_Eat.fbx` | Sitting Drinking | `SetEating(true)` için yedek | 457 kare, oturma hareketiyle başlıyor. El ve kol koddan geldiği için gerekmeyebilir; gerekirse sadece gövdenin lokmaya eğildiği kısım kırpılıp kullanılır |
| `A_Masked_Walk.fbx` | Sad Walk (In Place) | `IsMoving()` iken | Ağır, başı öne eğik. Adım sıklığı 170 cm/sn'ye göre `Play Rate` ile ayarlanmalı (ayak kaymasın) |
| `A_Masked_Stand.fbx` | Standing Idle | Durunca, ensede beklerken ve ihlalde | Kafayı kod oyuncuya çeviriyor; uzanan kol koddan (`HandTarget`) |

Mixamo'da oturarak kadeh kaldırma, dökme ve uzatma animasyonu yok; kollar koddan geldiği için gerekmiyor.

Zaman kalırsa (ikisi de kısa, gövde montajı olarak):

- `AM_Nudge`: yanındaki misafirin dirsekle dürtmesi (~0,6 sn). Omuz ve gövde; el kodda kalır. Kodda `StartWarning` anına bağlanır.
- `AM_Cough`: omuz sarsılması (~0,8 sn). Serhat'ın öksürük sesiyle; ses senkronu için montajda notify.

Bu ikisi için kodda çalan bir çağrı yok, Kerem'in eklemesi gerekir.

## Kerem'den gerekenler (kod tarafı)

Animasyonu oyuna sokmak C++ değişikliği istiyor; bu Kerem'in alanı. Konuşulacak arayüz:

1. `ASofraGuest` ve `ASofraMasked` içine `USkeletalMeshComponent`, Anim Blueprint sınıfı editörden seçilebilir olsun. İskelet atanmışsa statik gövde mesh'i gizlensin; **kol ve el modelleri kalsın.**
2. Omuz noktası (`ShoulderRight`, `TickHands` içinde) iskelet varsa omuz kemiğinden ya da soketten okunsun; yoksa bugünkü sabit değer.
3. Anim Blueprint'in okuyacağı public getter'lar: `IsEating()`, `IsBowing()`, `IsFrozen()` (şu an `bEating`, `bBowing`, `bFrozen` private; sadece `IsStaring()` var). Maskelide `IsMoving()` ve `IsReaching()` zaten var.
4. Kafa: kodun hesapladığı bakış rotasyonu bir getter ile verilsin (ör. `GetHeadRotation()`, `HeadPivot`'un göreli rotasyonu). Anim Blueprint bunu kafa kemiğine uygular.
5. (Zaman kalırsa) uyarı anında `AM_Nudge` / `AM_Cough` montajını çalan bir çağrı.

Kerem kodu yazana kadar `ABP_Guest` içinde bu değişkenleri (`bEating`, `bBowing`, `HeadRotation`) kendin oluştur ve elle değiştirerek test et. Kod gelince sadece getter'lara bağlarsın.

## Unreal'a alma ayarları

- Önce `SK_Guest_YBot.fbx`: Skeletal Mesh olarak al, iskelet adı `SK_Guest_Skeleton`. Klasör `Content/Sofra/Characters/Guest`.
- Sonra animasyonlar: `Skeleton` olarak `SK_Guest_Skeleton`'ı seç, `Import Mesh` kapalı, `Import Animations` açık, root motion kapalı. Adlar dosya adlarıyla aynı kalsın (`A_...`).
- Ölçek: Mixamo cm, Unreal cm. Y Bot ~180 cm. Masa yüksekliği koddaki el pozlarına göre (~79–82 cm el, 124 cm kaldırma) ayarlı; Hüseyin'le sandalye ve masa uyumunu kontrol et.
- Oturma pozunda kalçanın sandalyeye oturması için idle'ı sahnede bir kez dene; gerekirse iskelet mesh'in yerini (Skeletal Mesh bileşeninin konumu) aşağı kaydır, animasyona dokunma.
- `.uasset` dosyaları birleştirilemez; `Content/Sofra/Characters/Guest` ve `Masked` klasörlerinde sadece sen çalış, gruba yaz.

## Sıra ve zaman

| Adım | İş | Bağımlılık | Durum |
|---|---|---|---|
| 1 | Mixamo'dan Y Bot + oturuş, baş eğme, maskeli yürüme ve duruş | yok | **Bitti** (FBX'ler repoda) |
| 2 | Unreal 5.8'de içe aktarma, `ABP_Guest`: Idle / Bow durumları, kafa kemiği, kolları gizleme; değişkenlerle elle test | 1, Unreal 5.8 | Sırada |
| 3 | Kerem'le arayüzü konuş (yukarıdaki 5 madde) | 2 | |
| 4 | `ABP_Masked`: yürüme / duruş | 2 | |
| 5 | Efe'nin figürünü Mixamo'da rig et, iskeleti değiştir (animasyonlar aynı kemik adlarıyla oturur) | Efe figürü teslim edince | |
| 6 | Zaman kalırsa: dürtme, öksürük | Kerem'in çağrıyı eklemesi | |

En kritik kısım 2: gövde oturuşu kodun elleriyle birleşince sofra canlanır; ekmek sahnesi (oyunun kalbi) bununla kendini gösterir.

GOREVLER.md'deki kutuları bitirdikçe işaretle.
