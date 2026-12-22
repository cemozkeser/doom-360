# Insta360 ONE RS'te DOOM

Kameranın kendi 240×240 dokunmatik ekranında, saniyede yaklaşık 65 kareyle oynanabilir DOOM.
**Sağa sola dönmek için kamerayı çeviriyorsun.** [English](README.md)

Oyun SD karttan çalışır. Kameranın flash belleğine hiçbir şey yazılmaz: kartı çıkarınca kamera
eski haline döner.

| Hareket | DOOM'da |
|---|---|
| Kamerayı sağa sola çevir | Dön |
| Yukarı kaydır ve basılı tut | İleri yürü (daha uzun kaydır: koş) |
| Aşağı kaydır ve basılı tut | Geri git |
| RECORD tuşu | Ateş et |
| Kısa dokunuş | Kapı aç, düğmeye bas |
| Yana hızlı kaydır | Silah değiştir |
| Güç tuşu | DOOM'dan çık, kameraya dön |

Henüz ses yok.

## Önce bunu oku

- **Yalnızca v2.0.11.4_build3 firmware'li ONE RS içindir** (kamerada v2.0.11 görünür). Program,
  bellekteki firmware kodunu kontrol eder; uymuyorsa hiçbir şey yazmadan durur.
- **Tek bir** kamera gövdesinde, 4K Boost lensle, toplam yarım saat kadar denendi. Seninki farklı davranabilir.
- Çalışan bir kameranın belleğine yazar. Burada sorun çıkarmadı ama kamerayı dondurabilir ve
  kimse sıfır risk sözü veremez. **Sorumluluk sana aittir**, garantini de etkileyebilir.
- Karta asla değiştirilmiş firmware dosyası koyma. Bu projenin buna ihtiyacı yok.

## Gerekenler

- exFAT bir SD kart ve kamera gövdenin tam seri numarası
- Linux veya WSL kurulu Windows; `git curl python3 make gcc-arm-linux-gnueabi`

## Derle ve oyna

```sh
tools/fetch.sh                                  # doomgeneric ve Freedoom'u indirir
tools/build.sh                                  # build/doom dosyasını üretir
tools/make-card.sh /kart/yolu SERI_NUMARAN      # SD kartı hazırlar
```

1. Kartı kapalı kameraya tak. Lens takılı olsun, USB takılı olmasın.
2. Bir dakika bekle, sonra kamerayı aç.
3. DOOM yaklaşık 25-40 saniye sonra başlar. O zamana kadar RECORD tuşuna basma.

Dönüş hassasiyeti ve zorluk gibi ayarlar karttaki `doom/doom.conf` dosyasındadır. Oyun
başlamazsa `doom/log.txt` dosyasına bak.

**Kamera donarsa:** kapanana kadar güç tuşuna basılı tut (ya da pili çıkar), kartı çıkar ve
kamerayı yeniden aç.

Kamerasız deneme, çalışma mantığı ve lisans için [English](README.md) sayfasına bak.
