# Rig ve animasyon planı (Enes)

`docs/GOREVLER.md` içindeki 3. maddenin uygulama planı. Kodda (`SofraGuest`, `SofraMasked`, `SofraDirector`) şu an ne olduğuna bakılarak yazıldı.

## Kodun bugün yaptığı

- Misafir şu an küplerden oluşuyor: koni gövde + `HeadPivot` altında küre kafa ve maske. **Hareket eden tek şey kafa.**
- Kafayı kod döndürüyor (`ASofraGuest::Tick`). Durumlar:
  - `SetStaring`: oyuncuya döner (hızlı, ani). Uyarı ve ihlal anı.
  - `SetBowing`: başını öne eğer, gözler tabakta (maskeli girince).
  - `SetEating`: vahşi yeme döngüsü. Tabağa dalar (**0,2–0,3 sn**), başını yana savurarak lokmayı koparır (**0,3–0,45 sn**, bu anda masaya yemek dökülür), ağzı dolu çiğner (**0,9–2 sn**). Misafire göre rastgele.
  - Uyarı: yandaki misafir başını **ağır ağır** kaldırır (~1,3 sn), sonra oyuncuya döner (~1,5 sn), çenesi hafif önde, kıpırdamadan bakar.
  - İhlal: herkes başını kaldırıp ~1 sn içinde döner, sinirli bakar: oyuncuya doğru eğilir, titrer, gözleri kırmızı yanar (graybox).
  - `SetWatchTarget`: bir aktöre bakar (çorbada yaşlıya, kadehte kendi kadehine, tuzda tuzu veren/alan birbirine).
- Kadeh ve tuzu kod taşıyor (`MoveProp`), ele bağlı değiller:
  - Kadeh kaldırma: masadan **0,8 sn**'de kalkar, yaşlı önce, diğerleri 0,5–0,9 sn gecikmeyle. Hedef: misafirin ayak noktasından ileri 46 cm, sağa 16 cm, yukarı 118 cm. **4 sn** havada durur.
  - Yere dökme: **0,6 sn**'de sağ yana iner (sağa 46, ileri 8, yukarı 92 cm) ve 115° yatar. 2,6 sn öyle kalır.
  - Tuz: misafirden misafire **0,7 sn**'de kayar, her **1,5 sn**'de bir sonrakine geçer.
- Maskeli: yol üzerinde **110 cm/sn** yürür, belli noktalarda **3,2 sn** durup oyuncuya döner. İhlalde olduğu yerde durur.
- Çanı kimse çalmıyor; sadece ses. Çan animasyonu gerekmez.

Bundan çıkan üç kural:

1. **Kafa ve boyun animasyonlarda neredeyse sabit kalsın.** Kafayı kod döndürüyor; animasyon da döndürürse ikisi kavga eder. Animasyon gövdeyi, omuzları, kolları oynatır; kafa yönünü kod verir.
2. **Hepsi yerinde (in place) olsun, root motion yok.** Maskeliyi kod yürütüyor.
3. **Elin vardığı nokta, kodun eşyayı götürdüğü noktayla aynı olsun** ve süreler yukarıdaki saniyelere otursun. Eşyayı ele bağlamak yerine eli eşyaya götürüyoruz; jam için en az riskli yol bu.

## Strateji: modeli bekleme

Efe'nin figürü henüz yok. Beklemek yerine:

1. **Şimdi:** Mixamo'nun hazır karakteriyle (Y Bot vb.) animasyonları seç, düzenle, Unreal'a al. Kontrolü küp sahnede değil, test haritasında iskelet üzerinde yap.
2. **Figür gelince:** Figürü Mixamo'ya yükle, otomatik rig et. Mixamo iskeletinin kemik adları aynı olduğu için animasyonlar aynı iskelete oturur; tek iş, figürün iskeletini Unreal'da ortak iskelet olarak seçmek.
3. **Maskeli ve yeni misafir (final)** aynı figürden türüyorsa aynı iskeleti kullansın: tek iskelet, tek animasyon seti.

## Teslim listesi

Klasör: `Content/Sofra/Characters/Guest` (misafir) ve `Content/Sofra/Characters/Masked`.
Adlandırma: iskelet `SK_Guest`, animasyonlar `A_...`, tek seferlik olanlar montaj `AM_...`, Anim Blueprint `ABP_Guest`.

| Öncelik | Dosya | Ne | Kodda nereye bağlanıyor | Süre / not |
|---|---|---|---|---|
| 1 | `SK_Guest` + rig | Figür, Mixamo otomatik rig | Gövde koninin yerine geçer | T/A poz, cübbe kolları gövdeye yapışmasın (Efe ile) |
| 1 | `A_Sit_Idle` | Oturarak bekleme, hafif nefes | Varsayılan durum | Döngü, 4–6 sn, çok az hareket. Herkesin aynı anda nefes almaması için başlangıcı rastgele |
| 2 | `A_Sit_Eat` | Vahşi yeme: iki elle tabağa dal, kopar, çiğne | `SetEating(true)` | Kodun ritmine otur: dalış 0,25 / koparma 0,4 / çiğneme 1–2 sn. Kafayı kod yapıyor, sen kollar, omuzlar, dirsekler masada |
| 2 | `A_Sit_Angry` | Sinirli duruş: omuzlar kalkık, yumruklar masada | `IsAngry()` | Poz + hafif titreme. Gövde eğilmesi ve gözler kodda |
| 2 | `A_Sit_Bow` | Omuzlar düşer, gövde öne kapanır, eller kucakta | `SetBowing(true)` | Poz + çok hafif titreme. Başı kod eğiyor; sen sırt ve omuz |
| 3 | `AM_Toast_Raise` | Kadehi kaldırıp tutma | `ToastRaise` | Kalkış 0,8 sn, sonra ~4 sn tutma (döngülü bölüm). Sağ el, ileri 46 / sağ 16 / yukarı 118 cm |
| 3 | `AM_Toast_Pour` | Kolu sağ yana indirip bileği çevirme | `ToastPour` | 0,6 sn iniş, 2,6 sn tutma. Sağa 46 / ileri 8 / yukarı 92 cm |
| 4 | `AM_Pass_Right` | Sağdakine uzatma | `SaltHop` | 0,7 sn uzanma, toplam 1,5 sn içinde bitmeli |
| 4 | `A_Masked_Walk` | Maskelinin yürüyüşü, ağır, törensel | `SofraMasked` yürürken | Yerinde, **110 cm/sn**'ye göre adım sıklığı ayarlı (ayak kaymasın) |
| 4 | `A_Masked_Stand` | Ayakta bekleme | Durunca ve ihlalde | 3,2 sn duruş. Kafayı kod oyuncuya çeviriyor |

### Listede olmayan ama oyun tasarımında geçenler

`OYUN.md` ipucunu "dirseğiyle dürter" ve uyarıyı "öksürür" diye anlatıyor; şu an kod sadece kafayı çeviriyor. Zaman kalırsa bunlar oyunu en çok güzelleştiren iki animasyon (ikisi de kısa):

- `AM_Nudge`: yanındaki misafirin dirsekle dürtmesi (~0,6 sn). Kodda `StartWarning` anına bağlanır.
- `AM_Cough`: omuz sarsılması, el ağza (~0,8 sn). Serhat'ın öksürük sesiyle birlikte. Sesle senkron için montajda bir notify koy.

Bu ikisi için Kerem'le konuş: kodda onları çalan bir çağrı yok, eklenmesi gerekecek.

## Kerem'den gerekenler (kod tarafı)

Animasyonu oyuna sokmak C++ değişikliği istiyor; bu Kerem'in alanı. Konuşulacak arayüz:

1. `ASofraGuest` ve `ASofraMasked` içine `USkeletalMeshComponent` eklenmesi, Anim Blueprint sınıfının editörden seçilebilmesi.
2. Anim Blueprint'in okuyabilmesi için `IsEating()`, `IsBowing()` gibi public getter'lar (şu an `bEating` ve `bBowing` private, sadece `IsStaring()` var).
3. Kafa: kodun hesapladığı bakış açısı, Anim Blueprint'in en sonunda `Transform (Modify) Bone` ile **boyun/kafa kemiğine** uygulanır (`mixamorig:Head`, gerekirse yarısı `mixamorig:Neck`). `HeadPivot` aynı hesabı yapmaya devam eder, sadece sonucu kemiğe verilir.
4. Montajların çağrılması: `ToastRaise` → `AM_Toast_Raise`, `ToastPour` → `AM_Toast_Pour`, `SaltHop` → veren misafirde `AM_Pass_Right`.
5. Maskelide `IsMoving()` zaten var: Anim Blueprint yürüme/duruş arasını bununla seçer.

Kerem kodu yazana kadar sen `ABP_Guest` içinde bu değişkenleri (`bEating`, `bBowing`) kendin oluştur ve elle açıp kapatarak test et. Kod gelince sadece değişkenleri getter'lara bağlarsın.

## Unreal'a alma ayarları

- Mixamo'dan indirirken: **FBX for Unity/Unreal**, ilk indirmede **With Skin**, sonrakilerde **Without Skin**, **In Place** işaretli (yürüyüşte).
- Unreal'da import: `Skeleton` olarak `SK_Guest`'in iskeletini seç, `Import Animations` açık, root motion kapalı.
- Ölçek: Mixamo cm verir, Unreal de cm. Figür ~170–180 cm değilse sandalye ve masayla uyumu Hüseyin'le kontrol et (masa yüksekliği koddaki 92–118 cm değerlerine göre ayarlı).
- Oturma pozunda kalçanın sandalye yüksekliğine oturması için idle'ı sahnede bir kez dene; gerekirse iskeletin kök kemiğini biraz aşağı kaydır, animasyona dokunma.
- Dosya boyutu: animasyon FBX'leri küçüktür, sorun çıkmaz. `.uasset` dosyaları birleştirilemez; `Content/Sofra/Characters` klasöründe sadece sen çalış, gruba yaz.

## Sıra ve zaman

| Adım | İş | Bağımlılık |
|---|---|---|
| 1 | Mixamo'da hazır karakterle `A_Sit_Idle`, `A_Sit_Eat`, `A_Sit_Bow` | yok, hemen başla |
| 2 | `ABP_Guest`: Idle / Eat / Bow durumları, elle test | 1 |
| 3 | Kerem'le arayüzü konuş (yukarıdaki 5 madde) | 2 |
| 4 | Kadeh kaldırma ve dökme montajları, saniyelere göre kırp | 1 |
| 5 | Efe'nin figürünü rig et, iskeleti değiştir | Efe figürü teslim edince |
| 6 | Tuz uzatma, maskeli yürüme/duruş | 5 |
| 7 | Zaman kalırsa: dürtme, öksürük | Kerem'in çağrıyı eklemesi |

En kritik kısım 1–2: idle ve yeme oturunca sofra canlanır; ekmek sahnesi (oyunun kalbi) bununla kendini gösterir. Kalanlar sırayla, servis servis.

GOREVLER.md'deki kutuları bitirdikçe işaretle.
