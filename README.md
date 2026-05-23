# tarsau — Sıkıştırmasız Arşivleme Programı

Sakarya Üniversitesi · Bilgisayar Mühendisliği · Sistem Programlama

`tarsau`, `tar`/`zip` gibi çalışan ancak **sıkıştırma yapmayan** bir arşivleme programıdır. Yalnızca ASCII metin dosyalarını tek bir `.sau` arşivinde birleştirir ve istendiğinde, dosyaları orijinal izinleriyle birlikte geri açar. C dilinde yazılmıştır ve Linux/Unix ortamında çalışır.

## Derleme

```bash
make            # tarsau çalıştırılabilir dosyasını üretir
make clean      # üretilen dosyaları siler
```

## Kullanım

```bash
# Arşivleme (birleştirme):
./tarsau -b t1 t2 t3 t4.txt t5.dat -o s1.sau

# -o verilmezse varsayılan arşiv adı a.sau olur:
./tarsau -b t1 t2 t3

# Arşivi açma (d1 dizinine; dizin yoksa oluşturulur):
./tarsau -a s1.sau d1

# Dizin verilmezse dosyalar geçerli dizine açılır:
./tarsau -a s1.sau
```

## .sau Arşiv Formatı

Arşiv iki bölümden oluşur:

1. **Organizasyon (içerik) bölümü** — İlk 10 bayt, bu bölümün ASCII boyutudur. Ardından her kayıt `|` ile ayrılır. Bir kaydın alanları virgülle ayrılır: `dosya adı,izinler,boyut`.
2. **Arşivlenmiş dosyalar** — Dosya içerikleri, son kaydın hemen ardından, aralarında ayraç olmadan ASCII olarak art arda yer alır. Her dosyanın sınırı `boyut` alanından bilinir.

Örnek:

```
0000000057t1,600,14|t2,600,13|t3.txt,700,17|t5.dat,600,13merhaba dunya...
```

## Özellikler ve Kısıtlar

- Yalnızca ASCII metin dosyaları kabul edilir; uyumsuz dosyada `... giriş dosyasının formatı uyumsuzdur!` mesajı verilir.
- En fazla 32 giriş dosyası, toplam en fazla 200 MB.
- Açılan dosyalar arşivlendikleri andaki izinlerle (`chmod`) geri yüklenir.
- Bozuk/uygunsuz arşivde `Arşiv dosyası uygunsuz veya bozuk!` mesajı verilir.
- Tüm hata durumlarında program çökmeden, anlamlı mesajla sonlanır.

## Dosyalar

- `tarsau.c` — kaynak kod
- `Makefile` — derleme betiği
- `tarsau_rapor.pdf` — geliştirme raporu

## Ekip

- KIANOUSH SEDDIGHPOUR — G221210571
