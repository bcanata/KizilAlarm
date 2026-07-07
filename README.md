# Kızıl Alarm — Yangın/Alev Alarmı

**ESP32-CAM** tabanlı bir **yangın/alev algılama alarm sistemi**. Bir alev
sensörü ateş gördüğü anda alarma geçer: kart üzerindeki beyaz flaş LED'i
uyarı için 3 kez yakıp söndürür, o anki kamera karesini fotoğraf olarak
kaydeder ve web panelinde canlı görüntü, alarm fotoğrafları ve olay
günlüğünü sunar.

> **TÜBİTAK 4006** Bilim Fuarı için okulda geliştirilmiştir.

---

## Nasıl çalışır?

- Alev sensörünün dijital çıkışı (`DOUT`) sürekli okunur. Alev varken hat
  **LOW** olur (`FLAME_ACTIVE_LEVEL = LOW`).
- Alev algılanınca `triggerAlarm()` çalışır: alarm sayacı artar, kamera karesi
  yakalanıp saklanır, günlüğe kayıt düşülür ve flaş LED dizisi başlar.
- **Soğuma süresi (cooldown) 5 sn** (`ALARM_COOLDOWN_MS`): bir alarmdan sonra
  5 saniye içinde tekrar tetiklenmez, böylece tek olay tek alarm sayılır.
- **Flaş uyarısı** bloklamadan (`millis()` ile) çalışır: 150 ms aralıkla
  6 geçiş = **3 kez yanıp sönme**.
- **Fotoğraf halka tamponu**: son **5** alarm karesi RAM/PSRAM'de tutulur;
  dolunca en eski silinir.
- **Olay günlüğü**: son **20** olay (zaman damgası + mesaj) döngüsel olarak
  saklanır; açılışta "Sistem hazır" kaydı düşülür.

Sıcaklık eşiği veya yumuşatma yoktur — sensörün dijital alev çıkışı doğrudan
okunur; tek "ayar" alev sensörünün aktif seviyesidir.

## Donanım

| Bileşen | Görev | Pin |
|---------|-------|-----|
| **AI-Thinker ESP32-CAM** | Kamera (OV2640) + Wi-Fi + işlemci | — |
| **Alev sensörü** (ör. KY-026, dijital çıkış) | Ateş algılama | `GPIO12` (INPUT_PULLUP, aktif LOW) |
| **Beyaz flaş LED** (kart üzerinde) | Görsel alarm | `GPIO4` |

> Not: Bazı KY-026 modüllerinde alev varken çıkış HIGH olur. Modülün tersse
> koddaki `FLAME_ACTIVE_LEVEL` değerini `HIGH` yap. Kamera pin haritası
> AI-Thinker ESP32-CAM'e göredir. Görüntü PSRAM varken **VGA**, yoksa **QVGA**.

## Wi-Fi paneli

- **Ağ adı:** `KizilAlarm` — **şifresiz** (açık ağ)
- **Adres:** <http://192.168.4.1>
- İnternet gerekmez; tüm arayüz cihaza gömülüdür.

| Uç nokta | Yöntem | İşlev |
|----------|--------|-------|
| `/` | GET | Panel (HTML) |
| `/api/status` | GET | Anlık alarm durumu, sayaç, kalan cooldown, günlük (JSON) |
| `/capture` | GET | Anlık kamera karesi (JPEG) |
| `/alarm/0` … `/alarm/4` | GET | Kayıtlı alarm fotoğrafı (JPEG) |
| `/api/test` | POST | Alarmı elle tetikle (fuar demosu için) |
| `/api/clear` | POST | Fotoğrafları, sayaçları ve günlüğü sıfırla |

Panel `/api/status`'ı 5 sn'de, canlı görüntüyü 1,5 sn'de bir yeniler; alarm
anında kırmızıya döner ve **"ALEV ALGILANDI!"** gösterir.

## Kurulum ve yükleme

Arduino IDE (harici kütüphane gerekmez, tümü ESP32 çekirdeğinde):

1. **ESP32** kart desteğini kur; kart: **AI Thinker ESP32-CAM**.
2. Kart ayarları: Partition **Huge APP (3MB No OTA / 1MB SPIFFS)**,
   Upload Speed **115200**, Flash **QIO / 40MHz**.
3. `KizilAlarm.ino`'yu aç ve yükle.
4. `KizilAlarm` ağına bağlan, <http://192.168.4.1> adresini aç.

## Dosya yapısı

```
KizilAlarm/
├── KizilAlarm.ino    # firmware: kamera, alev algılama, alarm/flaş/foto/günlük, HTTP sunucu
└── web_assets.h      # gömülü web paneli (HTML/CSS/JS, PROGMEM)
```

## Notlar

- Fotoğraflar yalnızca RAM/PSRAM'de tutulur; cihaz kapanınca silinir.
- Erişim noktası **şifresizdir** — sınıf/fuar ortamı içindir; kalıcı kurulumda
  parola eklenmesi önerilir.
- `build/` klasörü derleyici çıktısıdır; repoya dahil edilmez (`.gitignore`).
