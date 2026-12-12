# Görev dağılımı

Ekip 6 kişi. İsmi belli olmayan roller "belirlenecek" olarak duruyor.

| # | Rol | Kim |
|---|---|---|
| 1 | Kod ve birleştirme | Kerem |
| 2 | Sahne ve ışık | Hüseyin |
| 3 | Rig ve animasyon | Enes |
| 4 | Modelleme (Tripo) | Efe |
| 5 | Ses ve müzik | Serhat |
| 6 | Tasarım, test ve sunum | belirlenecek |
| 7 | UI/UX tasarımı | Alp |

Bir işi bitirince kutusunu işaretle (`- [x]`) ve push et.

## Herkes için kurallar

- Önce çirkin ama çalışan hali, sonra güzeli. Modeller gelene kadar küple oynanır.
- Herkes kendi klasörüne koyar. Haritaya yerleştirmeyi sahne sorumlusu yapar.
- Ana haritaya (`Content/Sofra/Maps`) sadece sahne sorumlusu dokunur. Kod ayrı bir test haritasında yazılır.
- Git kuralları `README.md` içinde.

## 1. Kod ve birleştirme (Kerem)

- [x] Küplerle çalışan ekmek sahnesi: dokun, müzik kesilsin, kafalar dönsün, mum sönsün
- [ ] Oturan oyuncu: bakış sınırı, etkileşim, beş fiil
- [x] Kural sistemi
- [ ] Misafir tepkileri: kafa dönmesi, öksürük, ipucu
- [x] Üç mum ve yanma
- [ ] Servis akışı (5 servis) ve final — beş servis de çalışıyor (ekmek, çorba, maskeli, tuz, kadeh); final kaldı
- [x] Servise atlama tuşları (1 ekmek, 2 çorba, 3 maskeli, 4 tuz, 5 kadeh)
- [x] Paketlenmiş build

## 2. Sahne ve ışık (Hüseyin)

- [x] Oda ve masa düzeni (küplerle taslak)
- [x] Mum ışığı, karanlık oda atmosferi
- [x] Kapı ve maskelinin yürüyüş yolu
- [x] Gelen modelleri sahneye yerleştirme
- [x] Post process ve sis
- [x] Yanma anında ışıkların kapanması
- [x] Oda dokuları (taş duvar, ceviz zemin, ahşap tavan ve kirişler), yer kilimi, 6 duvar mumluğu (masa mumlarını izler), raf ve sandık. Efe + Claude, bkz. `docs/MODELLER.md`

## 3. Rig ve animasyon (Enes)

Kafa dönmesi kodla yapılır, animasyonu gerekmez. Plan: `docs/ANIMASYON.md`. Mixamo FBX'leri (Y Bot, oturuş, baş eğme, maskeli yürüme/duruş) `Content/Sofra/Characters/Guest/Mixamo` içinde, Unreal'a alınmayı bekliyor. İskelet sadece gövdeyi oynatacak; kollar ve eller kodda kalıyor, kadeh, dökme ve uzatma için ayrı animasyon gerekmiyor.

- [ ] Figürü rigleme (Mixamo otomatik rig yeter)
- [ ] Oturarak bekleme
- [ ] Yeme, içme
- [ ] Kadeh kaldırma ve yere dökme
- [ ] Yandakine uzatma
- [ ] Başını öne eğme
- [ ] Maskelinin yürüyüşü

## 4. Modelleme (Efe, Tripo)

Öncelik sırasıyla:

- [x] Cübbeli, maskeli misafir figürü (tek model, 6-7 kez kopyalanacak)
- [x] Masa
- [x] Sandalye
- [x] Tabak
- [x] Ekmek
- [x] Mum ve şamdan
- [x] Çan
- [x] Çorba kasesi ve kaşık
- [x] Kadeh
- [x] Tuzluk
- [x] Maskeli (misafirden farklı maske, ayakta)
- [x] Yaşlı için ayırt edici bir parça (farklı maske ya da başlık)
- [x] Kapı
- [x] Duvar süsleri (zaman kalırsa)
- [x] Eller (sağ, sol) ve kaftan kolları (kırmızı, koyu): küre el ve silindir kol yerine. Koda bağlanması Kerem'de, bkz. `docs/MODELLER.md`

Teslim kuralları:

- Format FBX, klasör `Content/Sofra/Props` ve `Content/Sofra/Characters`.
- Dosya başına 100 MB sınırı var. Tripo çıktıları ağır olur, düşük poligon seçeneğiyle al. Hedef: prop başına 20 bin üçgenin altı, figür 50 bin üçgenin altı.
- Doku en fazla 2K.
- Bütün modellerde aynı stil tarifini kullan ki sahne tutarlı dursun.
- Figür rig için T ya da A pozunda olsun, cübbe kolları gövdeye yapışmasın.

## 5. Ses ve müzik (Serhat)

- [x] Aniden kesilebilen müzik döngüsü
- [x] Çan
- [x] Mum sönme
- [x] Oda ambiyansı
- [x] Öksürük
- [x] Çatal kaşık, kadeh sesleri
- [x] Maskelinin ayak sesi
- [x] Kapı
- [x] Yanma sesi
- [x] Final müziği

Format WAV, klasör `Content/Sofra/Audio`.

Dosyalar orada: hepsi 48 kHz, 16 bit WAV, tepe seviyesi -1 dB. Kaynak: ElevenLabs.

| Dosya | Ne | Koddaki yeri |
|---|---|---|
| `S_Music_Loop.wav` | Vals, yaylılar. 45 sn, stereo. Ek yeri çapraz geçişli, dikişsiz döner | `MusicLoop` |
| `S_Bell.wav` | Gümüş el çanı, 3 vuruş | `BellSound` |
| `S_Snuff.wav` | Mumu üfleyen ürkütücü nefes | `SnuffSound` |
| `S_Footstep.wav` | Tek adım, topuk ve tahta gıcırtısı. Mono | `FootstepSound` |
| `S_Heartbeat_Loop.wav` | Gergin kalp atışı. 4 sn dikişsiz döngü, mono. Tok vuruş laptopta da duyulsun diye 230 Hz ve tıkırtı yükseltildi | `HeartbeatSound` |
| `S_Breath.wav` | Ensede maskeli nefesi: uzun hırıltılı alış, tıslayan veriş. 3 sn, mono | `BreathSound` |
| `S_Wrong.wav` | Kaşığın yere düşmesi | `WrongSound` |
| `S_Room_Ambience_Loop.wav` | Rüzgâr ve saat tıkırtısı. 5 sn döngü, stereo | `AmbienceLoop` |
| `S_Cough.wav` | Derin, ihtar gibi öksürük | yok, bağlanacak |
| `S_Cutlery_Eat.wav` | Herkes birden yemek yiyor (çorba servisi) | yok, bağlanacak |
| `S_Glass_Set.wav` | Kadehi masaya bırakma | yok, bağlanacak |
| `S_Wine_Pour_Floor.wav` | Şarabın damla damla yere dökülmesi | yok, bağlanacak |
| `S_Door_Open.wav` | Kapıya 3 vuruş, sonra açılma (final) | `DoorSound` |
| `S_Burn.wav` | Sinematik boom ("yemek sensin") | yok, bağlanacak |
| `S_Music_Final.wav` | Bozulan müzik kutusu. 75 sn, sonu kararır | yok, bağlanacak |
| `S_Guest_Bite_1..3.wav` | Misafir ekmek/et ısırıp çiğniyor. Mono, 3 çeşit | `ASofraGuest::BiteEatSounds` |
| `S_Guest_Spoon_1..3.wav` | Misafir kaşıkla çorba içiyor. Mono, 3 çeşit | `ASofraGuest::SpoonEatSounds` |

Misafir yeme sesleri: her lokmada el ağza varınca (yeme döngüsünün 0.6'sı) misafirin kafasından bir ses çalar. Kaşıkla yerken çorba sesi, diğer durumlarda çiğneme sesi; perde her seferinde biraz değişir. Ses kısık (`EatVolume` 0.35) ve sadece yakından duyulur.

İçeri almak için `Scripts\run_assets.bat` çalıştırın:
- Kodda yeri olan yedi ses, `Placeholder` klasöründeki geçici seslerin yerine geçer. Kod değişmez.
- Diğerleri `/Game/Sofra/Audio` altına gelir; ortam sesi döngü olarak ayarlanır.

`Right` ve `Bite` için gerçek ses henüz yok, şimdilik geçici sesler çalıyor.

## 6. Tasarım, test ve sunum

- [ ] Beş servisin saniye saniye akış tablosu (hangi misafir ne zaman ne yapıyor)
- [ ] Ekip dışından birine oynatma, takıldığı yerleri not etme
- [ ] Jüri sunumu (2-3 dakika)
- [ ] Teslim sayfası ve kısa video

## 7. UI/UX tasarımı (Alp)

Oyun kuralı yazıyla anlatmaz; arayüz de anlatmamalı. Ekranda ne kadar az şey olursa o kadar iyi.

- [x] Logo ve yazı tipi
- [x] Ana menü (başla, çık)
- [x] Duraklatma menüsü
- [x] Bakış noktası (şu an beyaz bir nokta; bir şeye bakınca büyüyor)
- [x] Elde nesne varken ve etkileşim anında görsel geri bildirim
- [x] Yanma ekranı ve yemeğin sonu ekranı
- [x] Ayarlar: ses seviyesi, fare hassasiyeti, grafik (düşük/orta)

Görseller PNG, klasör `Content/Sofra/UI`. Menüleri oyuna bağlamayı Kerem yapar.

[UI önizlemeleri ve entegrasyon notları](ui/README.md)
