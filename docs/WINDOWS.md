# SLOPARENA on Windows

[Türkçe](#türkçe) | [English](#english)

## Türkçe

### Gerekenler

- 64 bit Windows 10 veya 11
- OpenGL 3.3 destekleyen bir ekran kartı ve güncel sürücüsü

Başka bir program kurman gerekmez.

### Kurulum

1. [Son sürüm sayfasını](https://github.com/karimon1/sloparena/releases/latest) aç. **Assets** altından
   `SLOPARENA-windows-x64.zip` dosyasını indir. (`Source code` dosyaları oyunu içermez.)
2. Zip dosyasına sağ tıkla, **Tümünü ayıkla** de. Oyunu zip'in içinden çalıştırma.
3. Çıkan klasörde `sloparena.exe` dosyasına çift tıkla. Klasördeki dosyaları birbirinden ayırma.
4. "Windows kişisel bilgisayarınızı korudu" uyarısı çıkarsa **Ek bilgi → Yine de çalıştır** de. Oyun dijital
   olarak imzalı olmadığı için çıkar. Dosyayı yalnızca yukarıdaki sayfadan indir.

### Güncelleme

Yeni zip'i indir, ayıkla ve eski klasörü sil. Ayarların `%APPDATA%\sloparena` klasöründe durur, silinmez.

### Arkadaşınla oynama

Windows ve Linux oyuncuları birlikte oynayabilir. **Herkeste aynı sürüm olmalı**; farklıysa
`PROTOCOL MISMATCH` yazısı çıkar.

Bir kişi oyunu kurar, diğerleri ona bağlanır:

- **Kuran:** `MULTIPLAYER → HOST A SERVER → START BROADCAST`. Windows güvenlik duvarı sorarsa
  `sloparena_server.exe` için izin ver.
- **Aynı evde / aynı Wi-Fi'de bağlanan:** `MULTIPLAYER → SERVER BROWSER`. Oyun listede yoksa
  `JOIN BY ADDRESS` ile kuranın yerel IP adresini yaz, örneğin `192.168.1.20:27960`.
- **İnternetten bağlanan:** `MULTIPLAYER → JOIN BY ADDRESS`, sonra kuranın dış IP adresi ve `:27960`.
  Kuran kişi modeminde **UDP 27960** portunu kendi bilgisayarına yönlendirmelidir.

Kuranın yerel IP adresi: Windows'ta `ipconfig`, Linux'ta `ip -4 addr`.

Modemde port açılamıyorsa (bazı internet sağlayıcıları dış IP'yi paylaştırır) iki taraf da
[Tailscale](https://tailscale.com/download) gibi bir özel ağ programı kurup aynı ağa katılabilir. Bağlanan
kişi `JOIN BY ADDRESS` alanına kuranın Tailscale adresini yazar (`100.` ile başlar); port açmak gerekmez.

### Sorun çıkarsa

| Sorun | Çözüm |
|---|---|
| `PROTOCOL MISMATCH` | Sürümler farklı. İki taraf da son sürümü indirsin. |
| `NO CARRIER: SERVER DID NOT ANSWER` | Adresi ve portu kontrol et. Kuranın güvenlik duvarı `sloparena_server.exe` için UDP'ye izin vermeli; internetten oynuyorsanız port yönlendirmesi gerekir. |
| `font missing` | 1.5.0 sürümünde, klasör yolunda Türkçe harf varsa çıkar. Son sürümü indir ya da klasörü `C:\sloparena` içine taşı. |
| DLL bulunamadı hatası | Zip'in tamamını ayıkla, `sloparena.exe` dosyasını klasöründen çıkarma. |
| Oyun hiç açılmıyor | Ekran kartı sürücüsünü güncelle. Windows 11'de Akıllı Uygulama Denetimi imzasız programları engelleyebilir. |
| Oyun yavaş | `SETTINGS → VIDEO`: Render Scale'i düşür, EDGE SMOOTHING'i kapat. |

## English

### Requirements

- 64-bit Windows 10 or 11
- a graphics card with OpenGL 3.3 and an up-to-date driver

Nothing else has to be installed.

### Install

1. Open the [latest release](https://github.com/karimon1/sloparena/releases/latest) and download
   `SLOPARENA-windows-x64.zip` under **Assets**. (The `Source code` files do not contain the game.)
2. Right-click the zip and choose **Extract All**. Do not run the game from inside the zip.
3. Double-click `sloparena.exe` in the extracted folder. Keep the files of that folder together.
4. If "Windows protected your PC" appears, choose **More info → Run anyway**. It appears because the game
   is not digitally signed. Only download it from the page above.

### Update

Download and extract the new zip, then delete the old folder. Your settings are kept in
`%APPDATA%\sloparena`.

### Play with a friend

Windows and Linux players can play together. **Everyone needs the same version**; otherwise the game
shows `PROTOCOL MISMATCH`.

One person hosts and the others join:

- **Host:** `MULTIPLAYER → HOST A SERVER → START BROADCAST`. If Windows Firewall asks, allow
  `sloparena_server.exe`.
- **Join on the same home network:** `MULTIPLAYER → SERVER BROWSER`. If the game is not listed, use
  `JOIN BY ADDRESS` with the host's local IP, e.g. `192.168.1.20:27960`.
- **Join over the internet:** `MULTIPLAYER → JOIN BY ADDRESS` with the host's public IP and `:27960`.
  The host must forward **UDP port 27960** on the router to their PC.

The host's local IP: `ipconfig` on Windows, `ip -4 addr` on Linux.

If the port cannot be forwarded (some providers share one public IP between customers), both sides can
install a private network program such as [Tailscale](https://tailscale.com/download) and join the same
network. Then join with the host's Tailscale address (it starts with `100.`); no port forwarding is needed.

### Troubleshooting

| Problem | Fix |
|---|---|
| `PROTOCOL MISMATCH` | Different versions. Both sides should download the latest release. |
| `NO CARRIER: SERVER DID NOT ANSWER` | Check the address and port. The host's firewall must allow UDP for `sloparena_server.exe`; over the internet the port must be forwarded. |
| `font missing` | Happens in 1.5.0 when the folder path has non-English letters. Download the latest release or move the folder to `C:\sloparena`. |
| A DLL was not found | Extract the whole zip and leave `sloparena.exe` in its folder. |
| The game does not start | Update the graphics driver. On Windows 11, Smart App Control can block unsigned programs. |
| The game is slow | `SETTINGS → VIDEO`: lower Render Scale, turn EDGE SMOOTHING off. |
