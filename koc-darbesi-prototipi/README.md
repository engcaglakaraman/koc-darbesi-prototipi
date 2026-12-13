# Koç Darbesi Prototipi

Tarımsal sulama hatlarında oluşan koç darbesini (water hammer) oluşturan, milisaniye düzeyinde ölçen ve Blynk üzerinden telefona bildiren ESP32 tabanlı IoT prototipi. Tasarım 1 projesi.

## Donanım

| Parça | ESP32 pini | Not |
|---|---|---|
| Basınç sensörü (DFRobot SEN0257, 0–1,6 MPa) | GPIO34 | 10 kΩ + 20 kΩ gerilim bölücü |
| Akış sensörü (YF-S201) | GPIO27 | 10 kΩ + 20 kΩ gerilim bölücü |
| Röle IN1 – 12 V pompa | GPIO25 | LOW ile çeker |
| Röle IN2 – 12 V solenoid vana | GPIO26 | LOW ile çeker |

Pompa ve vanaya ters paralel 1N4007 diyot bağlıdır. 12 V tarafı ESP32'den ayrıdır.

## Kodlar

| Klasör | Ne yapar |
|---|---|
| `asama1_basinc_okuma` | Basınç sensörünü okur, bar cinsinden Seri Monitör'e yazar |
| `asama2a_role_testi` | Pompa ve vanayı röle üzerinden sırayla açıp kapatır |
| `asama3_blynk` | Blynk uygulaması, darbe ölçümü (1 ms aralıkla) ve bildirim |
| `asama4_antisok` | Aşama 3 + yumuşak (anti-şok) kapanış ve kaçak algılama |

## Kurulum

1. Arduino IDE'ye ESP32 kart desteğini ve **Blynk** kütüphanesini kur.
2. `asama3_blynk` ya da `asama4_antisok` klasöründeki `secrets_example.h` dosyasını aynı klasöre **`secrets.h`** adıyla kopyala.
3. `secrets.h` içine kendi Blynk template ID, token ve Wi-Fi bilgilerini yaz.
4. Kodu ESP32'ye yükle, Seri Monitör'ü 115200 baud ile aç.

`secrets.h` `.gitignore` içinde olduğu için GitHub'a yüklenmez.

## Blynk veri akışları

| Pin | Veri |
|---|---|
| V0 | Basınç (bar) |
| V1 | Akış (L/dk) |
| V2 | Pompa (aç/kapa) |
| V3 | Vana (aç/kapa; kapatılınca darbe ölçümü) |
| V4 | Son darbenin tepe basıncı |

Olaylar: `koc_darbesi` (artış ≥ 0,3 bar) ve `kacak` (basınç %30'dan fazla düşerse).

## Seri Monitör komutları (Aşama 4)

| Komut | İşlev |
|---|---|
| `p` | Pompa aç/kapa |
| `v` | Vana aç |
| `k` | Ani kapat ve ölç |
| `t` | Ani kapanış otomatik testi |
| `y` | Yumuşak kapat ve ölç |
| `u` | Yumuşak kapanış otomatik testi |

## Sonuçlar (özet)

- Ani kapanış: ortalama +1,57 bar artış (5 geçerli deneme)
- Aynı gün ani kapanış +0,84 bar, yumuşak kapanış +0,02 bar ve altı
- Kaçak algılama: basınç 0,76 → 0,35 bar düşünce pompa durdu, vana kapandı, bildirim gönderildi
