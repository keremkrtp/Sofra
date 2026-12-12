# Modeller (Tripo)

Tüm modeller Tripo Studio'da üretildi. Önce GPT Image 2.5 ile referans resim, ardından HD Model (H3.5) ile 3B'ye çevrildi.

- Ayarlar: 2K doku, PBR, ışık temizleme (de-light) açık.
- Stil: Anadolu / Osmanlı esintisi, eskitilmiş iç mekân. Referans için `docs/art/Sofra_Stil_Sayfasi_v1.png`.
- Promptlar: `docs/art/tripo_promptlari.md`.

## Klasör yapısı

Her modelin kendi klasörü var. FBX'in yanındaki `tripo_convert_*.fbm` klasörü dokuları tutar. **Bu klasörün adını değiştirme**, çünkü FBX dokuları bu adla arıyor. Unreal'da FBX'i içe aktarınca dokular ve materyal kendiliğinden gelir.

## Ölçek

Tripo dışa aktarmada modeller yaklaşık 1 birim boyunda gelir, gerçek ölçüde değildir. Unreal'da içe aktarırken ya da sahneye koyduktan sonra aşağıdaki ölçülere göre ölçekle.

| Model | Klasör | Gerçek ölçü (yaklaşık) | Poligon sınırı |
|---|---|---|---|
| Misafir gövdesi | Characters/Misafir_Govde | 175 cm boy, A pozu | 40k |
| Maskeli gövdesi | Characters/Maskeli_Govde | 175 cm boy, A pozu | 40k |
| Misafir maskesi | Characters/Maske_Misafir | 20 cm yükseklik | 10k |
| Maskeli maskesi | Characters/Maske_Maskeli | 26 cm yükseklik | 10k |
| Yaşlı başlığı (maske + külah) | Characters/Maske_Yasli | 32 cm yükseklik | 15k |
| Masa | Props/Masa | 280 × 100 cm, 75 cm yükseklik | 20k |
| Sandalye | Props/Sandalye | 95 cm yükseklik | 10k |
| Kapı | Props/Kapi | 240 cm yükseklik | 20k |
| Ekmek | Props/Ekmek | Ø26 cm, 9 cm yükseklik | 10k |
| Kase | Props/Kase | Ø25 cm | 10k |
| Tabak | Props/Tabak | Ø26 cm | 10k |
| Kaşık | Props/Kasik | 20 cm uzunluk | 10k |
| Kadeh | Props/Kadeh | 17 cm yükseklik | 10k |
| Tuzluk | Props/Tuzluk | 8–10 cm yükseklik | 10k |
| Şamdan ve mum | Props/Samdan | 38 cm yükseklik | 10k |
| Çan | Props/Can | 18 cm yükseklik | 10k |
| Kilim (duvar) | Props/Kilim | 160 cm yükseklik | 10k |
| Sini (duvar) | Props/Sini | Ø60 cm | 10k |
| Sağ el | Characters/El_Sag | 19 cm uzunluk | 6k |
| Sol el | Characters/El_Sol | 19 cm uzunluk | 6k |
| Kaftan kolu, koyu | Characters/Kol_Koyu | 30 cm boy, ağız Ø11 cm | 3k |
| Kaftan kolu, kırmızı | Characters/Kol_Kirmizi | 30 cm boy, ağız Ø11 cm | 3k |
| Duvar mumluğu (pirinç aplik + mum) | Props/Mumluk | 44 cm yükseklik | 3k |
| Çeyiz sandığı | Props/Sandik | 110 cm uzunluk | 6k |
| Asılı bakır raf (kaplarıyla) | Props/Raf | 120 cm genişlik | 9k |

## Notlar

- Maskeler ayrı parça. Figürün kafa kemiğine takılacak. Misafir ve yaşlı maskesi yarım maske, ağız açık kalıyor, çünkü yiyip içiyorlar.
- Figürlerin yüzünde sakal var. Yarım maske takılınca sadece alt kısmı görünür.
- Maskeli, misafirle aynı kalıpta; koyu cübbesiyle ayrılıyor. Ayakta yürüyecek.
- Rig için figürler A pozunda, kollar gövdeden ayrık (Mixamo otomatik rig için uygun).

## Eller ve kollar (kodda bağlı)

Küre el ve silindir kol yerine bu dört model kullanılıyor (`SofraLimbs`, `SofraTypes.cpp`). Eller dosyada eğik geldiği için parmak yönü, el sırtı, avuç ortası ve bilek modelden ölçülüp kodda tutuluyor; model yeniden dışa aktarılırsa bu ölçümler de yenilenmeli. Bekleyen el nefesle oynar, uzanan el içe döner, tutan el kadehi yandan kavrar, hızlı giderken parmaklar geriden gelir.

- **El_Sag / El_Sol:** Avuç aşağı, parmaklar bitişik ve hafif kıvrık, bilekte düz kesik. Oyuncunun `HandMesh` / `LeftHandMesh` küreleri ve misafirlerin `HandRight` / `HandLeft` küreleri yerine.
- **Kol_Koyu:** Koyu kaftan kolu. Oyuncunun `ArmMesh` / `LeftArmMesh` silindirleri (şu an koyu kumaş rengi) ve Maskeli için.
- **Kol_Kirmizi:** Kırmızı kaftan kolu. Misafirler ve yaşlı için `ArmLeft` / `ArmRight` silindirleri yerine.
- Kollar dik duran, iki ucu açık bir tüp; manşet (sırma şeritli geniş uç) altta. Silindir gibi boyuna esnetilebilir; manşet ele bakacak şekilde çevrilmeli.
- Ellerin parmak yönü Tripo'dan geldiği gibi; içe aktarınca `IMPORT_ROTATION` ile ya da kodda döndürülmesi gerekebilir.
- Bu modeller tek tek dışa aktarıldığı için dokular `<Ad>_basecolor.jpg` ve `<Ad>_normal.jpg` adıyla geliyor. `make_model_textures.py` bu adları da tanıyacak şekilde güncellendi; `import_models.py` listesine eklendiler.

## Oda: dokular, süsler ve ışık

Odanın kendisi (duvar, zemin, tavan) kodla kurulur (`SofraTestScene.cpp`); dokuları `Art/Room` altında:

| Doku | Ne | Döşeme |
|---|---|---|
| `Art/Room/Duvar.jpg` | Kireç sıvalı, isli moloz taş duvar | 260 cm'de bir tekrar |
| `Art/Room/Zemin.jpg` | Eski koyu ceviz tahta | 160 cm |
| `Art/Room/Tavan.jpg` | Koyu ahşap tavan ve kirişler | 220 cm (kirişler 140) |
| `Art/Room/YerKilimi.jpg` | Masanın altındaki Anadolu kilimi (kırmızı, madalyonlu) | tek parça, 520 × 290 cm |

- Dokular dikişsiz (1024). `import_models.py` bunları `/Game/Sofra/Room` altına alır ve `M_Sofra_Tile` materyalini kurar: doku dünya konumuna göre döşenir, kutu büyüse de esnemez. Sahne her yüzey için `AxisU`, `AxisV`, `TileCm` ve karartma rengini (`Tint`) verir.
- Dokular yoksa oda eski düz renkli kutulara döner; modeller yoksa graybox şekiller çıkar.
- **Mumluk:** 6 adet, yan duvarlarda ve kapı duvarında. Her birinde alev ve sıcak, gölgesiz bir nokta ışık var. Masadaki mumları izler: her sönen mumla bir aplik söner (önce oyuncunun yanındakiler), hepsi sönünce (yanma) kapı duvarındaki son ikisi de söner ve oda kararır. Maskeli gelip mumları kıstığında aplikler de kısılır.
- **Raf** sağ duvarda (misafirlerin arkasında), **Sandık** sol duvarda.
- **Sis:** hacimsel sis, alevlerin çevresinde hafif hale. Laptopta yavaşlarsa `SofraTestScene.cpp` içinde `bVolumetricFog = false`.
- **Post process:** pozlama sabit (3.5, değişmedi), kenar karartma, film greni, sıcak ve biraz soluk renk, alevlerde parlama, hafif renk sapması.
- Kontrol: `Scripts\run_model_shots.bat` artık oda için de görüntü alır (`m13_oda` … `m17_kilim_tavan`).
