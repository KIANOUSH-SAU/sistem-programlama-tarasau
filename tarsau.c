/*
 * tarsau.c  --  Sıkıştırmasız arşivleme programı (tar/zip benzeri, sıkıştırma yok)
 *
 * Derleme:
 *     make            (veya:  gcc -Wall -Wextra -o tarsau tarsau.c)
 *
 * Kullanım:
 *     ./tarsau -b dosya1 dosya2 ... [-o arsiv.sau]      (arşivle / birleştir)
 *     ./tarsau -a arsiv.sau [hedef_dizin]               (arşivi aç)
 *
 * -------------------------------------------------------------------------
 * .sau ARŞİV DOSYASI FORMATI
 * -------------------------------------------------------------------------
 * Arşiv dosyası iki bölümden oluşur:
 *
 *   1) ORGANİZASYON (İÇERİK) BÖLÜMÜ
 *      * İlk 10 bayt, bu bölümün ASCII formatındaki sayısal boyutudur
 *        (10 baytlık alanın kendisi de bu boyuta dahildir).
 *      * Ardından her kayıt '|' karakteri ile ayrılır.
 *      * Bir kaydın alanları virgülle ayrılır ve sırası şudur:
 *              <dosya adı>,<izinler>,<boyut>
 *        izinler oktal (ör. 644), boyut bayt cinsindendir.
 *      * Arşivlenen dosya içerikleri, son kaydın bitiminin HEMEN ardından
 *        başlar (ayraç ya da yeni satır yoktur).
 *
 *   2) ARŞİVLENMİŞ DOSYALAR
 *      * Dosya içerikleri ASCII olarak, aralarında hiçbir ayraç olmadan
 *        art arda yazılır. Her dosyanın sınırı, organizasyon bölümündeki
 *        "boyut" alanından bilinir.
 *
 *   Örnek:
 *     0000000042t1,600,14|t2,600,7|t3.txt,700,10merhaba dunya
 *     ikinci
 *     line3 abc
 *     ( ^ ilk 10 bayt = "0000000042", kayıtlar |, sonra içerikler bitişik )
 * -------------------------------------------------------------------------
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <errno.h>
#include <limits.h>

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

#define MAX_FILES         32
#define MAX_TOTAL_SIZE    (200L * 1024L * 1024L)   /* 200 MB */
#define HEADER_LEN_DIGITS 10                         /* ilk 10 baytlık boyut alanı */
#define MAX_NAME          256                        /* dosya adı için üst sınır */
#define MAX_HEADER_TEXT   ((MAX_NAME + 40) * MAX_FILES) /* kayıt metni üst sınırı */
#define DEFAULT_ARCHIVE   "a.sau"

/* Tek bir arşiv girdisinin meta bilgisi */
typedef struct {
    char name[MAX_NAME];
    long size;
    int  perm;          /* oktal izinler, ör. 0644 -> 644 olarak saklanır */
} entry_t;

/* ------------------------------------------------------------------ */
/* Bir dosyanın ASCII metin dosyası olup olmadığını denetler.          */
/* ASCII: her bayt 1..127 aralığında olmalı (NUL ve >127 -> uyumsuz).  */
/* Dönüş: 1 = metin, 0 = uyumsuz, -1 = açılamadı                        */
/* ------------------------------------------------------------------ */
static int is_ascii_text(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return -1;

    int c, ok = 1;
    while ((c = fgetc(f)) != EOF) {
        unsigned char uc = (unsigned char)c;
        if (uc == 0 || uc > 127) { ok = 0; break; }
    }
    fclose(f);
    return ok;
}

/* Dosya boyutunu bayt cinsinden döndürür (-1 hata) */
static long file_size(const char *path)
{
    struct stat st;
    if (stat(path, &st) != 0)
        return -1;
    return (long)st.st_size;
}

/* Dosya izinlerini oktal "okunur" sayı olarak döndürür (0644 -> 644) */
static int file_perm(const char *path)
{
    struct stat st;
    if (stat(path, &st) != 0)
        return -1;
    int p = st.st_mode & 0777;
    return (p / 64) * 100 + ((p / 8) % 8) * 10 + (p % 8);
}

/* "644" gösterimini gerçek mod değerine (0644) çevirir */
static mode_t perm_to_mode(int perm)
{
    int o0 = perm % 10;
    int o1 = (perm / 10) % 10;
    int o2 = (perm / 100) % 10;
    return (mode_t)((o2 << 6) | (o1 << 3) | o0);
}

/* ================================================================== */
/*                       -b : ARŞİVLEME                                */
/* ================================================================== */
static int do_archive(int argc, char **argv)
{
    entry_t entries[MAX_FILES];
    int     nfiles = 0;
    char    archive_name[PATH_MAX];
    long    total = 0;

    strcpy(archive_name, DEFAULT_ARCHIVE);

    /* argv[1] == "-b"; argv[2..] giriş dosyaları ve -o */
    for (int i = 2; i < argc; i++) {
        if (strcmp(argv[i], "-o") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "-o parametresinden sonra arşiv adı belirtilmedi!\n");
                return 1;
            }
            strncpy(archive_name, argv[i + 1], PATH_MAX - 1);
            archive_name[PATH_MAX - 1] = '\0';
            i++;
            continue;
        }

        if (nfiles >= MAX_FILES) {
            fprintf(stderr, "En fazla %d giriş dosyası verilebilir!\n", MAX_FILES);
            return 1;
        }

        const char *fname = argv[i];

        if (strlen(fname) >= MAX_NAME) {
            fprintf(stderr, "%s: dosya adı çok uzun (en fazla %d karakter)!\n",
                    fname, MAX_NAME - 1);
            return 1;
        }

        long sz = file_size(fname);
        if (sz < 0) {
            fprintf(stderr, "%s dosyası bulunamadı veya okunamıyor!\n", fname);
            return 1;
        }

        int t = is_ascii_text(fname);
        if (t < 0) {
            fprintf(stderr, "%s dosyası açılamadı!\n", fname);
            return 1;
        }
        if (t == 0) {
            fprintf(stderr, "%s giriş dosyasının formatı uyumsuzdur!\n", fname);
            return 1;
        }

        total += sz;
        if (total > MAX_TOTAL_SIZE) {
            fprintf(stderr, "Giriş dosyalarının toplam boyutu 200 MB'ı geçemez!\n");
            return 1;
        }

        strncpy(entries[nfiles].name, fname, MAX_NAME - 1);
        entries[nfiles].name[MAX_NAME - 1] = '\0';
        entries[nfiles].size = sz;
        entries[nfiles].perm = file_perm(fname);
        nfiles++;
    }

    if (nfiles == 0) {
        fprintf(stderr, "Arşivlenecek dosya belirtilmedi!\n");
        return 1;
    }

    /* --- Organizasyon bölümünün kayıt metnini hazırla ---
       Format: <isim>,<izin>,<boyut> ve kayıtlar '|' ile ayrılır. */
    char records[MAX_HEADER_TEXT];
    records[0] = '\0';
    for (int i = 0; i < nfiles; i++) {
        char part[MAX_NAME + 64];
        snprintf(part, sizeof(part), "%s%s,%d,%ld",
                 (i == 0) ? "" : "|",
                 entries[i].name, entries[i].perm, entries[i].size);
        strncat(records, part, sizeof(records) - strlen(records) - 1);
    }

    /* Organizasyon bölümünün toplam boyutu = 10 (boyut alanı) + kayıt metni */
    long org_len = (long)HEADER_LEN_DIGITS + (long)strlen(records);

    FILE *out = fopen(archive_name, "wb");
    if (!out) {
        fprintf(stderr, "Arşiv dosyası oluşturulamadı: %s\n", archive_name);
        return 1;
    }

    /* İlk 10 bayt: sıfır dolgulu, ASCII organizasyon-bölümü boyutu */
    fprintf(out, "%0*ld", HEADER_LEN_DIGITS, org_len);
    /* Kayıtlar */
    fputs(records, out);

    /* Dosya içerikleri: son kaydın hemen ardından, bitişik */
    for (int i = 0; i < nfiles; i++) {
        FILE *in = fopen(entries[i].name, "rb");
        if (!in) {
            fprintf(stderr, "%s okunamadı!\n", entries[i].name);
            fclose(out);
            return 1;
        }
        char buf[65536];
        size_t r;
        while ((r = fread(buf, 1, sizeof(buf), in)) > 0)
            fwrite(buf, 1, r, out);
        fclose(in);
    }

    fclose(out);
    printf("Dosyalar birleştirildi.\n");
    return 0;
}

/* ================================================================== */
/*                       -a : ARŞİVDEN ÇIKARMA                         */
/* ================================================================== */

/* İç içe dizinleri oluşturur (mkdir -p benzeri). Başarı 0, hata -1. */
static int make_dirs(const char *path)
{
    char tmp[PATH_MAX];
    size_t len;

    strncpy(tmp, path, sizeof(tmp) - 1);
    tmp[sizeof(tmp) - 1] = '\0';
    len = strlen(tmp);
    if (len == 0)
        return 0;
    if (tmp[len - 1] == '/')
        tmp[len - 1] = '\0';

    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(tmp, 0777) != 0 && errno != EEXIST)
                return -1;
            *p = '/';
        }
    }
    if (mkdir(tmp, 0777) != 0 && errno != EEXIST)
        return -1;
    return 0;
}

static int do_extract(int argc, char **argv)
{
    /* -a parametresinden sonra en fazla 2 parametre */
    if (argc < 3) {
        fprintf(stderr, "Arşiv dosyası uygunsuz veya bozuk!\n");
        return 1;
    }
    if (argc > 4) {
        fprintf(stderr, "-a parametresinden sonra en fazla 2 parametre olabilir!\n");
        return 1;
    }

    const char *archive_name = argv[2];
    const char *target_dir   = (argc == 4) ? argv[3] : NULL;

    /* İlk parametre *.sau ile bitmeli */
    size_t alen = strlen(archive_name);
    if (alen < 4 || strcmp(archive_name + alen - 4, ".sau") != 0) {
        fprintf(stderr, "Arşiv dosyası uygunsuz veya bozuk!\n");
        return 1;
    }

    FILE *in = fopen(archive_name, "rb");
    if (!in) {
        fprintf(stderr, "Arşiv dosyası uygunsuz veya bozuk!\n");
        return 1;
    }

    /* İlk 10 bayt -> organizasyon bölümünün boyutu */
    char lenbuf[HEADER_LEN_DIGITS + 1];
    if (fread(lenbuf, 1, HEADER_LEN_DIGITS, in) != (size_t)HEADER_LEN_DIGITS) {
        fprintf(stderr, "Arşiv dosyası uygunsuz veya bozuk!\n");
        fclose(in);
        return 1;
    }
    lenbuf[HEADER_LEN_DIGITS] = '\0';
    for (int i = 0; i < HEADER_LEN_DIGITS; i++) {
        if (lenbuf[i] < '0' || lenbuf[i] > '9') {
            fprintf(stderr, "Arşiv dosyası uygunsuz veya bozuk!\n");
            fclose(in);
            return 1;
        }
    }

    long org_len = atol(lenbuf);
    long records_len = org_len - HEADER_LEN_DIGITS;
    if (records_len <= 0 || records_len > MAX_HEADER_TEXT) {
        fprintf(stderr, "Arşiv dosyası uygunsuz veya bozuk!\n");
        fclose(in);
        return 1;
    }

    char *records = malloc(records_len + 1);
    if (!records) {
        fprintf(stderr, "Bellek hatası!\n");
        fclose(in);
        return 1;
    }
    if (fread(records, 1, records_len, in) != (size_t)records_len) {
        fprintf(stderr, "Arşiv dosyası uygunsuz veya bozuk!\n");
        free(records);
        fclose(in);
        return 1;
    }
    records[records_len] = '\0';

    /* Kayıtları ayrıştır: "isim,izin,boyut|isim,izin,boyut|..." */
    entry_t entries[MAX_FILES];
    int nfiles = 0;

    char *p = records;
    while (*p) {
        if (nfiles >= MAX_FILES) {
            fprintf(stderr, "Arşiv dosyası uygunsuz veya bozuk!\n");
            free(records); fclose(in); return 1;
        }

        /* isim: bir sonraki ',' karakterine kadar */
        char *name_start = p;
        while (*p && *p != ',') p++;
        if (*p != ',') { fprintf(stderr, "Arşiv dosyası uygunsuz veya bozuk!\n"); free(records); fclose(in); return 1; }
        size_t nlen = (size_t)(p - name_start);
        if (nlen == 0 || nlen >= MAX_NAME) { fprintf(stderr, "Arşiv dosyası uygunsuz veya bozuk!\n"); free(records); fclose(in); return 1; }
        memcpy(entries[nfiles].name, name_start, nlen);
        entries[nfiles].name[nlen] = '\0';
        p++; /* ',' atla */

        /* izin */
        int perm = 0;
        if (*p < '0' || *p > '9') { fprintf(stderr, "Arşiv dosyası uygunsuz veya bozuk!\n"); free(records); fclose(in); return 1; }
        while (*p >= '0' && *p <= '9') { perm = perm * 10 + (*p - '0'); p++; }
        if (*p != ',') { fprintf(stderr, "Arşiv dosyası uygunsuz veya bozuk!\n"); free(records); fclose(in); return 1; }
        p++; /* ',' atla */

        /* boyut */
        long sz = 0;
        if (*p < '0' || *p > '9') { fprintf(stderr, "Arşiv dosyası uygunsuz veya bozuk!\n"); free(records); fclose(in); return 1; }
        while (*p >= '0' && *p <= '9') { sz = sz * 10 + (*p - '0'); p++; }

        entries[nfiles].perm = perm;
        entries[nfiles].size = sz;
        nfiles++;

        /* Kayıt ayracı '|' ise atla; değilse metnin sonu olmalı */
        if (*p == '|') {
            p++;
        } else if (*p != '\0') {
            fprintf(stderr, "Arşiv dosyası uygunsuz veya bozuk!\n");
            free(records); fclose(in); return 1;
        }
    }

    if (nfiles == 0) {
        fprintf(stderr, "Arşiv dosyası uygunsuz veya bozuk!\n");
        free(records); fclose(in); return 1;
    }
    free(records);

    /* Hedef dizin verildiyse oluştur */
    if (target_dir) {
        if (make_dirs(target_dir) != 0) {
            fprintf(stderr, "%s dizini oluşturulamadı!\n", target_dir);
            fclose(in);
            return 1;
        }
    }

    /* İçerikler şu an dosya konumunda başlıyor; sırayla yaz */
    for (int i = 0; i < nfiles; i++) {
        char outpath[PATH_MAX + MAX_NAME + 2];
        if (target_dir) {
            if (strlen(target_dir) >= PATH_MAX) {
                fprintf(stderr, "Hedef dizin adı çok uzun!\n");
                fclose(in);
                return 1;
            }
            snprintf(outpath, sizeof(outpath), "%s/%s", target_dir, entries[i].name);
        } else {
            snprintf(outpath, sizeof(outpath), "%s", entries[i].name);
        }

        FILE *out = fopen(outpath, "wb");
        if (!out) {
            fprintf(stderr, "%s oluşturulamadı!\n", outpath);
            fclose(in);
            return 1;
        }

        long remaining = entries[i].size;
        char buf[65536];
        while (remaining > 0) {
            size_t want = (remaining < (long)sizeof(buf)) ? (size_t)remaining : sizeof(buf);
            size_t r = fread(buf, 1, want, in);
            if (r == 0) {
                fprintf(stderr, "Arşiv dosyası uygunsuz veya bozuk!\n");
                fclose(out); fclose(in); return 1;
            }
            fwrite(buf, 1, r, out);
            remaining -= (long)r;
        }
        fclose(out);

        /* Orijinal izinleri geri yükle */
        if (chmod(outpath, perm_to_mode(entries[i].perm)) != 0)
            fprintf(stderr, "%s için izinler ayarlanamadı (devam ediliyor).\n", outpath);
    }

    fclose(in);

    if (target_dir)
        printf("%s dizininde dosyalar açıldı.\n", target_dir);
    else
        printf("Dosyalar geçerli dizinde açıldı.\n");
    return 0;
}

/* ================================================================== */
/*                              main                                   */
/* ================================================================== */
int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr,
            "Kullanım:\n"
            "  %s -b dosya1 dosya2 ... [-o arsiv.sau]\n"
            "  %s -a arsiv.sau [hedef_dizin]\n",
            argv[0], argv[0]);
        return 1;
    }

    if (strcmp(argv[1], "-b") == 0)
        return do_archive(argc, argv);
    else if (strcmp(argv[1], "-a") == 0)
        return do_extract(argc, argv);

    fprintf(stderr, "Bilinmeyen parametre: %s (-b veya -a kullanın)\n", argv[1]);
    return 1;
}
