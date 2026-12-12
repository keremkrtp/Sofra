# Sofra UI teslimi

Content/Sofra/UI kaynak PNG klasörü. Kerem, PNG'leri Unreal Editor'da /Game/Sofra/UI klasörüne içe aktarabilir. Onizlemeler klasöründeki 1920 × 1080 görseller UMG yerleşim referansı. Düğme ve ayar etiketlerini UMG TextBlock ile ekle. Dokular için UI sıkıştırması, sRGB ve mipmap kapalı ayarlarıyla başla.

## Görsel dil

- Logo şeffaf PNG olarak hazır. Başlıklarda Georgia Regular, menü yazılarında Segoe UI Regular kullanıldı. Paket font dosyası içermez. Projede dağıtım hakkınız olan bir fontla Türkçe karakterleri kontrol edin.
- Yazı rengi #F3E6CF, panel #191314, odak #D8A376. Düğmelerin normal, odak ve basılı PNG'leri var. Odak halinde solda baklava belirir.
- Düğmeler 370 × 64 px. Ana menü, duraklatma ve finalde yatay ortala. Bakış PNG'leri 64 × 64 px ve ekranın tam ortasına bağlanır.

## Menü akışı

- Başla ilk servisi açar. Ayarlar ayar ekranını açar. Çık oyunu kapatır. İlk odak Başla.
- Esc duraklatma ekranını açar ve kapatır. Devam et aynı ana döner. Ayarlar ve Ana menü düğmeleri ilgili ekranı açar.
- Ayarlar ekranında ses seviyesi ve fare hassasiyeti kaydırıcı, grafik Düşük veya Orta. Değerleri uygulayıp kaydet. Geri, ayarların açıldığı menüye döner. Önizlemedeki değerler örnektir.
- Yeni misafirin oyuncuyu taklit ettiği final sahnesi tamamlanınca yemek sonu ekranını aç. Ana menü düğmesiyle dön.

## Oyun içi akış

- idle 6 px beyaz nokta, target 16 px halka. Etkileşilebilir hedefte target kullan. Görünüm hedefin fiziksel olarak etkileşilebilir olduğunu bildirir; sofra kurallarına göre değişmez.
- Elde nesne varken held alt parantezini göster. Elde nesneyle bir hedefe bakılırsa target katmanını held üstüne koy. Gerçekleşen etkileşimde pulse halkasını aynı merkeze bindir ve yaklaşık 160 ms içinde söndür. Kural ihlallerinde oyunun sahne tepkileri devreye girer.
- Masadaki mumlar canı gösterir. Üçüncü mum söndüğünde bakış noktasını gizle. Blackout ile yaklaşık 350 ms'de karart, 600 ms siyah tut ve aynı servisi baştan kur. Sahne hazır olunca 350 ms'de geri aç. Süreler öneridir.
- Servis sırasında kural, tuş hatırlatıcısı ve can sayacı gösterme. Çan, misafirler, müzik ve mumlar sahnedeki tepkileri verir.

Görsel paket ve önizlemeler hazır. UMG bağlantıları Kerem'e ait.

Ana menü ve finalde bakır sini kenarı, dokuma bordürü ve şamdanda mum kullanıldı. Menüdeki mum dekoratiftir. Oyundaki üç mum masanın parçasıdır.
