# Sofra

Game jam projesi. Unreal Engine 5.8, C++.

- Oyun tasarımı: [docs/OYUN.md](docs/OYUN.md)
- Görev dağılımı: [docs/GOREVLER.md](docs/GOREVLER.md)

## Kurulum

1. Epic Games Launcher'dan **Unreal Engine 5.8** kur (bu repo 5.8.4 ile derlendi).
2. Git kur, sonra:
   ```
   git clone https://github.com/keremkrtp/Sofra.git
   ```
3. `Sofra.uproject` dosyasına çift tıkla.

Visual Studio gerekmez: derlenmiş editör DLL'i repoda duruyor.

"Missing modules, rebuild?" diye sorarsa **No** de, editörü kapat, `git pull` yap ve tekrar aç.

## Çalışma kuralları

- İşe başlamadan önce `git pull`, iş bitince küçük parçalar halinde commit + push.
- `git pull` yapmadan önce editörü kapat (açıkken DLL kilitli kalır).
- `.uasset` ve `.umap` dosyaları birleştirilemez. Aynı dosyada aynı anda iki kişi çalışmasın; hangi dosyada olduğunu gruba yaz.
- Herkes kendi klasöründe çalışsın, ortak haritaya sadece bir kişi dokunsun.
- 100 MB'tan büyük dosya push edilemez. Büyük ses ve doku dosyalarını küçültüp ekle.
- C++ kodu değişince yeni DLL de repoya gelir, ayrıca bir şey yapmana gerek yok.

## Klasörler

```
Content/Sofra/Maps        haritalar
Content/Sofra/Characters  karakter modelleri ve animasyonlar
Content/Sofra/Props       masa, tabak, mum vb.
Content/Sofra/Audio       müzik ve efektler
Content/Sofra/Blueprints  blueprint'ler
Content/Sofra/UI          arayüz
Source/Sofra              C++ kodu
Scripts/build_editor.bat  editör modülünü derler (Visual Studio ister)
```

Oyun içi konsol tuşu: **F1** (Türkçe klavyede `~` çalışmadığı için).
