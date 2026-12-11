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

## Notlar

- Maskeler ayrı parça. Figürün kafa kemiğine takılacak. Misafir ve yaşlı maskesi yarım maske, ağız açık kalıyor, çünkü yiyip içiyorlar.
- Figürlerin yüzünde sakal var. Yarım maske takılınca sadece alt kısmı görünür.
- Maskeli, misafirle aynı kalıpta; koyu cübbesiyle ayrılıyor. Ayakta yürüyecek.
- Rig için figürler A pozunda, kollar gövdeden ayrık (Mixamo otomatik rig için uygun).
