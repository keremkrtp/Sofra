# Rig ve animasyon planı (Enes)

`docs/GOREVLER.md` içindeki 3. maddenin uygulama planı. Kodda (`SofraGuest`, `SofraMasked`, `SofraDirector`) şu an ne olduğuna bakılarak yazıldı; ellerin kodla oynamaya başladığı ("Eller, parlayan odak...") ve gövde modellerinin geldiği ("Modeller 3") commit'lerden sonra güncellendi.

## Kodun bugün yaptığı

- Misafir: Tripo gövdesi (`SM_Misafir_Govde`, kırpılmış) + `HeadPivot` altında ayrı dönen kafa ve maske + kodla oynayan **iki el ve iki kol** (statik mesh). İskelet yok.
- Kafayı kod döndürüyor (`ASofraGuest::Tick`):
  - `SetStaring`: oyuncuya döner (hızlı, ani). Uyarı ve ihlal anı.
  - `SetBowing`: başını öne eğer, eller kucağa.
  - `SetEating`: tabağa eğilip kalkar.
  - `SetWatchTarget`: bir aktöre bakar (yaşlıya, kadehe, tuzu verene).
  - `Nod`: kısa baş sallama (onay).
- **Elleri de kod oynatıyor** (`ASofraGuest::TickHands`). Her elin bir hedefi var, el oraya yumuşakça kayar, kol boyu (`ArmReach`) aşılmaz:
  - Hazır pozlar (`ESofraHandPose`, misafire göre yerel, cm): `Table` (50, ±13, 79), `Lap` (30, ±11, 62), `Plate` (63, ±6, 82), `Mouth` (18, ±3, 112), `Center` (46, ±4, 92), `Raise` (40, ±16, 124), `PourSide` (4, ±54, 104).
  - Yerken sağ el döngüde `Plate` → `Mouth` arasında gider gelir (`EatPeriod` ~2,4–2,6 sn).
  - `SetHandWorld`: eli dünyada bir noktaya uzatır (çan, yaşlıyı işaret, tuzu verip alma, kadehi tutma).
  - `GetHandLocation(bRight)`: elin o anki dünya konumu. **IK hedefi tam olarak bu.**
  - `SetFrozen` / bakarken: eller olduğu yerde donar.
- Kadeh, tuz ve çan gibi eşyaları kod taşıyor (`MoveProp`), el de aynı noktaya gidiyor.
  - Kadeh: 0,8 sn'de kalkar, yaşlı önce, diğerleri 0,5–0,9 sn gecikmeyle; `ToastHold` = 3 sn havada; sonra `PourSide` ile yana döker.
  - Tuz: her `SaltHopInterval` = 1,1 sn'de bir sonraki misafire geçer; veren sağ elle, alan sol elle tutar.
- Maskeli (`ASofraMasked`): yolda `WalkSpeed` = **170 cm/sn** yürür, durduğu noktalarda `PauseSeconds` = **5,5 sn** bekleyip oyuncuya döner. Oyuncunun ensesinde (`ReachAt`) uzun koluyla masaya, `HandTarget` noktasına elini koyar (`IsReaching`). Her ihlalde hızlanır ve yaklaşır (`ComeCloser`). İhlalde durur (`SetHalted`).
- Çanı bir misafir eliyle sallıyor (`SetHandWorld` + titreme). Çan animasyonu gerekmez.

## Yaklaşım: gövde animasyondan, eller IK'dan

Kod zaten her eli her karede doğru yere götürüyor ve süreler buna göre ayarlı. Bu yüzden:

1. **Kollar ve eller IK ile kodun hedefine gider.** Anim Blueprint her karede `GetHandLocation(false/true)` değerini alır, `Two Bone IK` ile `mixamorig:LeftHand` / `mixamorig:RightHand` kemiğini oraya götürür (dirsek yönü için omzun arkasında ve aşağısında bir joint target). Kadeh kaldırma, yere dökme, tuz uzatma, çanı sallama, yaşlıyı işaret etme ve yeme bunun içinde; **ayrı animasyon yapılmaz.** Kodun saniyeleri değişse bile animasyon bozulmaz.
2. **Gövde animasyondan gelir.** Oturma, nefes, omuz düşüşü, sırtın kapanması. Kafa ve boyun animasyonda sabit kalsın; kafa yönünü kod veriyor.
3. **Kafa:** kodun hesapladığı bakış, Anim Blueprint'in sonunda `Transform (Modify) Bone` ile `mixamorig:Head` kemiğine (gerekirse yarısı `mixamorig:Neck`) uygulanır.
4. **Hepsi yerinde (in place), root motion yok.** Maskeliyi kod yürütüyor.

Statik el ve kol mesh'leri, iskelet gelince gizlenir. Hesap kodda kalır, sadece görüntüyü iskelet verir.

## Mixamo'dan indirilenler

Klasör: `Content/Sofra/Characters/Guest/Mixamo/` (ham FBX, Unreal'a henüz alınmadı). Hepsi Y Bot iskeletinde; FBX Binary, 30 fps, animasyonlar Without Skin.

| Dosya | Mixamo'daki adı | Ne için | Not |
|---|---|---|---|
| `SK_Guest_YBot.fbx` | Y Bot (With Skin, T-pose) | Geçici iskelet ve figür | Efe'nin figürü rig edilene kadar |
| `A_Sit_Idle.fbx` | Sitting Idle ("Sitting With Breathing Idle") | Varsayılan oturuş | Döngü, hafif nefes |
| `A_Sit_Idle_Table.fbx` | Seated Idle ("Hands On A Table") | Alternatif oturuş | Sofraya daha uygun; eller zaten IK'dan geleceği için gövde duruşuna göre seçilsin |
| `A_Sit_Bow.fbx` | Sitting Idle ("Hands Resting On Thighs") | `SetBowing(true)` | Sırt ve omuz; başı kod eğiyor. Gerekirse Unreal'da omuzlar biraz daha düşürülür |
| `A_Sit_Eat.fbx` | Sitting Drinking | `SetEating(true)` için yedek | 457 kare, oturma hareketiyle başlıyor. Yeme IK ile çözülürse gerekmeyebilir; gerekirse sadece gövdenin öne eğildiği kısım kırpılıp kullanılır |
| `A_Masked_Walk.fbx` | Sad Walk (In Place) | `IsMoving()` iken | Ağır, başı öne eğik. Adım sıklığı 170 cm/sn'ye göre `Play Rate` ile ayarlanmalı (ayak kaymasın) |
| `A_Masked_Stand.fbx` | Standing Idle | Durunca, ensede beklerken ve ihlalde | Kafayı kod oyuncuya çeviriyor; uzanan kol IK'dan (`HandTarget`) |

Mixamo'da oturarak kadeh kaldırma, dökme ve uzatma animasyonu yok; yukarıdaki IK yaklaşımı bu yüzden de seçildi.

Zaman kalırsa (ikisi de kısa, gövde montajı olarak):

- `AM_Nudge`: yanındaki misafirin dirsekle dürtmesi (~0,6 sn). Omuz ve gövde; eli IK yine kodun verdiği yere götürür. Kodda `StartWarning` anına bağlanır.
- `AM_Cough`: omuz sarsılması (~0,8 sn). Serhat'ın öksürük sesiyle; ses senkronu için montajda notify.

Bu ikisi için kodda çalan bir çağrı yok, Kerem'in eklemesi gerekir.

## Kerem'den gerekenler (kod tarafı)

Animasyonu oyuna sokmak C++ değişikliği istiyor; bu Kerem'in alanı. Konuşulacak arayüz:

1. `ASofraGuest` ve `ASofraMasked` içine `USkeletalMeshComponent`, Anim Blueprint sınıfı editörden seçilebilir olsun. İskelet atanmışsa statik gövde, el ve kol mesh'leri gizlensin.
2. Anim Blueprint'in okuyacağı public getter'lar: `IsEating()`, `IsBowing()`, `IsFrozen()` (şu an `bEating`, `bBowing`, `bFrozen` private; sadece `IsStaring()` var). Maskelide `IsMoving()` ve `IsReaching()` zaten var.
3. `GetHandLocation(bool bRight)` şu an `UFUNCTION` değil; `BlueprintPure` yapılsın ki Anim Blueprint IK hedefi olarak okuyabilsin. Maskeli için de elin o anki dünya konumunu veren bir getter.
4. Kafa: kodun hesapladığı bakış rotasyonu bir getter ile verilsin (ör. `GetHeadRotation()`, `HeadPivot`'un göreli rotasyonu). Anim Blueprint bunu kafa kemiğine uygular.
5. (Zaman kalırsa) uyarı anında `AM_Nudge` / `AM_Cough` montajını çalan bir çağrı.

Kerem kodu yazana kadar `ABP_Guest` içinde bu değişkenleri (`bEating`, `bBowing`, `RightHandTarget` ...) kendin oluştur ve elle değiştirerek test et. Kod gelince sadece getter'lara bağlarsın.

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
| 2 | Unreal 5.8'de içe aktarma, `ABP_Guest`: Idle / Bow durumları, kafa kemiği, iki el için Two Bone IK; değişkenlerle elle test | 1, Unreal 5.8 | Sırada |
| 3 | Kerem'le arayüzü konuş (yukarıdaki 5 madde) | 2 | |
| 4 | `ABP_Masked`: yürüme / duruş, uzanan kol IK | 2 | |
| 5 | Efe'nin figürünü Mixamo'da rig et, iskeleti değiştir (animasyonlar aynı kemik adlarıyla oturur) | Efe figürü teslim edince | |
| 6 | Zaman kalırsa: dürtme, öksürük | Kerem'in çağrıyı eklemesi | |

En kritik kısım 2: oturuş ve IK ile eller oturunca sofra canlanır; ekmek sahnesi (oyunun kalbi) bununla kendini gösterir.

GOREVLER.md'deki kutuları bitirdikçe işaretle.
