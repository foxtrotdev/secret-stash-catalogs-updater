#include <stdio.h>
#include <stdlib.h>
#include <dirent.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <string>
#include <vector>
#include <algorithm>
#include <map>

#include <orbis/libkernel.h>
#include <orbis/CommonDialog.h>
#include <orbis/MsgDialog.h>
#include <orbis/Sysmodule.h>

#include "graphics.h"
#include "controller.h"
#include "sscu_core.h"
#include "packages.h"
#include "phone_server.h"
#include "qrcodegen.h"

#define FRAME_WIDTH 1920
#define FRAME_HEIGHT 1080
#define FONT_PATH "/app0/assets/fonts/Gontserrat-Regular.ttf"

static Scene2D *g_scene = NULL;
static FT_Face g_fontHeadline = NULL;
static FT_Face g_fontTitle = NULL;
static FT_Face g_fontH2 = NULL;
static FT_Face g_fontNav = NULL;
static FT_Face g_fontBody = NULL;
static FT_Face g_fontSmall = NULL;
static FT_Face g_fontLog = NULL;
static FT_Face g_fontTiny = NULL;

static Controller g_ctrl;
static int g_frameID = 0;
static bool g_dirty = true;

/* ------------------------------------------------------------------ */
/* Languages + translations (en default)                               */
/* ------------------------------------------------------------------ */

enum Lang { L_EN = 0, L_PL, L_ES, L_PT, L_FR, L_DE, L_IT, L_NL, L_TR, L_COUNT };

static int g_lang = L_EN;
static const char *LANG_CODES[L_COUNT] = { "en", "pl", "es", "pt", "fr", "de", "it", "nl", "tr" };
static const char *LANG_NAMES[L_COUNT] = { "English", "Polski", "Español", "Português (Brasil)", "Français", "Deutsch", "Italiano", "Nederlands", "Türkçe" };

enum Key {
    K_PACKAGES, K_SOURCES, K_LOGS, K_CHECKS, K_ABOUT, K_SYNC, K_RESULT, K_KB_TITLE, K_NAV_UPDATE,
    K_NAV_PACKAGES, K_NAV_SOURCES, K_READY, K_NO_SYNC1, K_SOURCE, K_VERSION, K_WARN_L, K_ERR2,
    K_SELECT, K_REFRESH, K_ADD, K_DELETE, K_BACK_LIST, K_BACK_CATALOGS, K_RETURN_DASH,
    K_ALL_CATALOGS, K_PKGS_WORD, K_TITLES_WORD, K_ITEM, K_OF, K_NO_CATALOGS, K_DETAILS, K_TITLE_L,
    K_TID_L, K_TYPE_L, K_REGION_L, K_SIZE_L, K_MINFW_L, K_CATALOG_L, K_SOURCES_L, K_NO_SOURCES,
    K_MORE_SOURCES, K_KIND_GAME, K_KIND_UPDATE, K_KIND_DLC, K_KIND_APP, K_UNKNOWN, K_SRC_EMPTY1,
    K_SRC_EMPTY2, K_LOCAL_FILE, K_URL, K_FILE_MISSING, K_NOT_SYNCED, K_LAST, K_DL, K_COPIED,
    K_FAILED, K_SRC_DELETED, K_SRC_LIMIT, K_SRC_DUP, K_SRC_INVALID, K_KB_BACKSPACE, K_KB_CLEAR,
    K_KB_OK, K_KB_CANCEL, K_LOGS_EMPTY1, K_LINES, K_CHECKS_EMPTY, K_PROGRAM, K_PURPOSE,
    K_PURPOSE_TEXT, K_PATHS, K_LANGUAGE, K_CREDITS, K_CREDITS_TEXT, K_WORKING, K_STAGE,
    K_STAGE_NET, K_STAGE_CAT, K_STAGE_CUSTOM, K_STAGE_CHECKS, K_STAGE_APP, K_STAGE_FINAL,
    K_SYNC_NOTE, K_SYNC_MSG, K_DONE, K_WARNING, K_RES_REMEMBER, K_LOG_DETAILS, K_FAILED_L,
    K_APP_CURRENT, K_APP_NO_NET, K_APP_DL_FAIL, K_APP_SIZE, K_APP_HASH, K_APP_SPACE, K_APP_MAGIC,
    K_APP_PENDING, K_APP_SAVED, K_CAT_UNCHANGED, K_CAT_UPDATED,
    K_DIALOG_FIRST, K_DIALOG_RESULT, K_FMT_DONE, K_FMT_SOURCES, K_FMT_PACKAGES, K_FMT_LOGS,
    K_FMT_LANG, K_NO_PKGS_CAT, K_NAV_INFO, K_SRC_HELP_URL, K_SRC_ADDED_INFO, K_KB_PLACEHOLDER,
    K_PKG_PARSE_ERR, K_MOVE, K_OPEN, K_SHOW_JSON, K_VIEW_EXAMPLE, K_BACK_DETAILS, K_BACK_SOURCES,
    K_START_UPDATE, K_SWITCH_TAB, K_SCROLL, K_CATALOGS_WORD, K_JSON, K_SS_READY, K_SS_NOT_FOUND,
    K_SS_HINT, K_CAT_ACTIVE, K_LAST_OK, K_LAST_WARN, K_UPDATE_CATALOGS, K_UPDATE_SUB,
    K_FIRST_STEP1, K_FIRST_STEP2, K_UPDATE_SOURCE, K_CHANGE, K_RESET, K_SAVED, K_RESET_DONE,
    K_EDIT_SOURCE_TITLE, K_BASE_PLACEHOLDER, K_INVALID_URL, K_PHONE_TITLE, K_PHONE_HINT,
    K_PHONE_WIFI, K_PHONE_NO_NET, K_PHONE_UNAVAILABLE, K_PHONE_ADDED, K_PHONE_SET_IP, K_STEP1,
    K_STEP2, K_STEP3, K_JSON_ADDED, K_UPDATE,
    K_MANAGE_CATALOGS, K_ACTIVE, K_DISABLED_SECTION, K_REMOVE, K_RESTORE,
    K_REMOVED, K_RESTORED, K_NO_DISABLED, K_DISABLE, K_ACTIVATE,
    K_DISABLED_DONE, K_ACTIVATED_DONE, K_HOLD_REMOVE,
    K_HOLD_REMOVE_HINT, K_ADD_CATALOG_CRUMB, K_SS_FOUND,
    K_SS_VER_FMT, K_SS_VERSION_UNKNOWN, K_SS_PATH_FMT, K_BOOTSTRAP, K_COUNT,
};

#define SEP "\x1f"
#define R(a,b,c,d,e,f,g,h,i) a SEP b SEP c SEP d SEP e SEP f SEP g SEP h SEP i SEP

/* Order of languages in each row: en, pl, es, pt, fr, de, it, nl, tr */
static const char *ROW_DATA[K_COUNT] = {
    R("Packages","Pakiety","Paquetes","Pacotes","Paquets","Pakete","Pacchetti","Pakketten","Paketler"),
    R("Add catalog","Dodaj katalog","Añadir catálogo","Adicionar catálogo","Ajouter un catalogue","Katalog hinzufügen","Aggiungi catalogo","Catalogus toevoegen","Katalog ekle"),
    R("Logs","Logi","Registros","Logs","Journaux","Protokolle","Log","Logboeken","Kayıtlar"),
    R("Checks","Kontrole","Comprobaciones","Verificações","Vérifications","Prüfungen","Controlli","Controles","Kontroller"),
    R("About","O aplikacji","Acerca de","Sobre","À propos","Über","Informazioni","Over","Hakkında"),
    R("Updating","Aktualizacja","Actualizando","Atualizando","Mise à jour","Aktualisierung","Aggiornamento","Bijwerken","Güncelleniyor"),
    R("Result","Wynik","Resultado","Resultado","Résultat","Ergebnis","Risultato","Resultaat","Sonuç"),
    R("Add link","Dodaj link","Añadir enlace","Adicionar link","Ajouter un lien","Link hinzufügen","Aggiungi link","Link toevoegen","Bağlantı ekle"),
    R("Home","Start","Inicio","Início","Accueil","Start","Home","Home","Ana sayfa"),
    R("Packages","Pakiety","Paquetes","Pacotes","Paquets","Pakete","Pacchetti","Pakketten","Paketler"),
    R("Catalogs","Katalogi","Catálogos","Catálogos","Catalogues","Kataloge","Cataloghi","Catalogi","Kataloglar"),
    R("Ready.","Gotowe.","Listo.","Pronto.","Prêt.","Bereit.","Pronto.","Klaar.","Hazır."),
    R("No update yet","Brak aktualizacji","Sin actualización","Sem atualização","Aucune mise à jour","Noch kein Update","Nessun aggiornamento","Nog geen update","Henüz güncelleme yok"),
    R("Source","Źródło","Fuente","Fonte","Source","Quelle","Fonte","Bron","Kaynak"),
    R("Version","Wersja","Versión","Versão","Version","Version","Versione","Versie","Sürüm"),
    R("warnings","ostrzeżenia","avisos","avisos","avertissements","Warnungen","avvisi","waarschuwingen","uyarı"),
    R("errors","błędy","errores","erros","erreurs","Fehler","errori","fouten","hatalar"),
    R("Select","Wybierz","Seleccionar","Selecionar","Sélectionner","Auswählen","Seleziona","Selecteren","Seç"),
    R("Refresh","Odśwież","Actualizar","Atualizar","Actualiser","Aktualisieren","Aggiorna","Vernieuwen","Yenile"),
    R("Add","Dodaj","Añadir","Adicionar","Ajouter","Hinzufügen","Aggiungi","Toevoegen","Ekle"),
    R("Delete","Usuń","Borrar","Excluir","Supprimer","Löschen","Elimina","Verwijderen","Sil"),
    R("Back: list","Wstecz: lista","Atrás: lista","Voltar: lista","Retour : liste","Zurück: Liste","Indietro: elenco","Terug: lijst","Geri: liste"),
    R("Back: Catalogs","Wstecz: katalogi","Atrás: catálogos","Voltar: catálogos","Retour : catalogues","Zurück: Kataloge","Indietro: cataloghi","Terug: catalogi","Geri: kataloglar"),
    R("Back to Home","Wróć do Start","Volver a Inicio","Voltar ao Início","Retour à Accueil","Zurück zu Start","Torna a Home","Terug naar Home","Ana sayfaya dön"),
    R("All catalogs","Wszystkie katalogi","Todos los catálogos","Todos os catálogos","Tous les catalogues","Alle Kataloge","Tutti i cataloghi","Alle catalogi","Tüm kataloglar"),
    R("packages","paczek","paquetes","pacotes","paquets","Pakete","pacchetti","pakketten","paket"),
    R("titles","tytułów","títulos","títulos","titres","Titel","titoli","titels","başlık"),
    R("Item","Pozycja","Elemento","Item","Élément","Eintrag","Voce","Item","Öğe"),
    R("of","z","de","de","sur","von","di","van","/"),
    R("No catalogs yet. Go to Catalogs > Add catalog.","Brak katalogów. Przejdź do Katalogi > Dodaj katalog.","Sin catálogos. Ve a Catálogos > Añadir catálogo.","Sem catálogos. Vá para Catálogos > Adicionar catálogo.","Aucun catalogue. Allez dans Catalogues > Ajouter un catalogue.","Keine Kataloge. Gehe zu Kataloge > Katalog hinzufügen.","Nessun catalogo. Vai in Cataloghi > Aggiungi catalogo.","Geen catalogi. Ga naar Catalogi > Catalogus toevoegen.","Katalog yok. Kataloglar > Katalog ekle bölümüne gidin."),
    R("Details","Szczegóły","Detalles","Detalhes","Détails","Details","Dettagli","Details","Ayrıntılar"),
    R("Title","Tytuł","Título","Título","Titre","Titel","Titolo","Titel","Başlık"),
    R("Title ID","Tytuł ID","ID de título","ID do título","ID de titre","Titel-ID","ID titolo","Titel-ID","Başlık kimliği"),
    R("Type","Typ","Tipo","Tipo","Type","Typ","Tipo","Type","Tür"),
    R("Region","Region","Región","Região","Région","Region","Regione","Regio","Bölge"),
    R("Size","Rozmiar","Tamaño","Tamanho","Taille","Größe","Dimensione","Grootte","Boyut"),
    R("Min firmware","Min. firmware","Firmware mín.","Firmware mín.","Firmware min.","Min. Firmware","Firmware min.","Min. firmware","Min. yazılım"),
    R("Catalog","Katalog","Catálogo","Catálogo","Catalogue","Katalog","Catalogo","Catalogus","Katalog"),
    R("Sources","Źródła","Fuentes","Fontes","Sources","Quellen","Fonti","Bronnen","Kaynaklar"),
    R("No links","Brak linków","Sin enlaces","Sem links","Aucun lien","Keine Links","Nessun link","Geen links","Bağlantı yok"),
    R("... and %d more","... i %d więcej","... y %d más","... e mais %d","... et %d de plus","... und %d weitere","... e altri %d","... en nog %d","... ve %d tane daha"),
    R("game","gra","juego","jogo","jeu","Spiel","gioco","game","oyun"),
    R("update","aktualizacja","actualización","atualização","mise à jour","Update","aggiornamento","update","güncelleme"),
    R("DLC","DLC","DLC","DLC","DLC","DLC","DLC","DLC","DLC"),
    R("app","aplikacja","app","app","app","App","app","app","uygulama"),
    R("unknown","nieznany","desconocido","desconhecido","inconnu","unbekannt","sconosciuto","onbekend","bilinmiyor"),
    R("No custom links.","Brak własnych linków.","Sin enlaces propios.","Sem links próprios.","Aucun lien personnalisé.","Keine eigenen Links.","Nessun link personale.","Geen eigen links.","Özel bağlantı yok."),
    R("Add link","Dodaj link","Añadir enlace","Adicionar link","Ajouter un lien","Link hinzufügen","Aggiungi link","Link toevoegen","Bağlantı ekle"),
    R("Local","Lokalny","Local","Local","Local","Lokal","Locale","Lokaal","Yerel"),
    R("URL","URL","URL","URL","URL","URL","URL","URL","URL"),
    R("file not found","brak pliku","archivo no encontrado","arquivo não encontrado","fichier introuvable","Datei fehlt","file non trovato","bestand niet gevonden","dosya bulunamadı"),
    R("not synced","brak synchronizacji","sin sincronizar","não sincronizado","non synchronisé","nicht synchronisiert","non sincronizzato","niet gesynchroniseerd","eşitlenmedi"),
    R("last:","ostatnio:","último:","último:","dernier :","zuletzt:","ultimo:","laatst:","son:"),
    R("downloaded","pobrano z sieci","descargado","baixado","téléchargé","heruntergeladen","scaricato","gedownload","indirildi"),
    R("copied locally","skopiowano lokalnie","copiado localmente","copiado localmente","copié localement","lokal kopiert","copiato localmente","lokaal gekopieerd","yerelden kopyalandı"),
    R("failed","błąd","error","falha","échec","Fehler","errore","mislukt","hata"),
    R("Source deleted","Usunięto źródło","Fuente eliminada","Fonte excluída","Source supprimée","Quelle gelöscht","Fonte rimossa","Bron verwijderd","Kaynak silindi"),
    R("Source limit reached (32)","Osiągnięto limit źródeł (32)","Límite de fuentes alcanzado (32)","Limite de fontes atingido (32)","Limite de sources atteinte (32)","Quellenlimit erreicht (32)","Limite fonti raggiunto (32)","Bronlimiet bereikt (32)","Kaynak sınırına ulaşıldı (32)"),
    R("This source already exists","To źródło już istnieje","Esta fuente ya existe","Esta fonte já existe","Cette source existe déjà","Diese Quelle existiert bereits","Questa fonte esiste già","Deze bron bestaat al","Bu kaynak zaten var"),
    R("Use https:// or /data/ or /mnt/","Użyj https:// lub /data/ lub /mnt/","Usa https:// o /data/ o /mnt/","Use https:// ou /data/ ou /mnt/","Utilisez https:// ou /data/ ou /mnt/","Nutze https:// oder /data/ oder /mnt/","Usa https:// o /data/ o /mnt/","Gebruik https:// of /data/ of /mnt/","https:// veya /data/ veya /mnt/ kullanın"),
    R("Backspace","Backspace","Borrar","Apagar","Retour arrière","Rücktaste","Cancella","Backspace","Sil"),
    R("Clear","Wyczyść","Limpiar","Limpar","Effacer","Leeren","Pulisci","Wissen","Temizle"),
    R("OK","OK","OK","OK","OK","OK","OK","OK","OK"),
    R("Cancel","Anuluj","Cancelar","Cancelar","Annuler","Abbrechen","Annulla","Annuleren","İptal"),
    R("No logs","Brak logów","Sin registros","Sem logs","Aucun journal","Keine Protokolle","Nessun log","Geen logs","Kayıt yok"),
    R("Lines","Linie","Líneas","Linhas","Lignes","Zeilen","Righe","Regels","Satırlar"),
    R("No checks","Brak kontroli","Sin comprobaciones","Sem verificações","Aucune vérification","Keine Prüfungen","Nessun controllo","Geen controles","Kontrol yok"),
    R("Program","Program","Programa","Aplicativo","Programme","Programm","Programma","Programma","Uygulama"),
    R("Purpose","Przeznaczenie","Propósito","Objetivo","Objet","Zweck","Scopo","Doel","Amaç"),
    R("Updates Secret Stash catalogs.","Aktualizuje katalogi Secret Stash.","Actualiza catálogos de Secret Stash.","Atualiza catálogos do Secret Stash.","Met à jour les catalogues Secret Stash.","Aktualisiert Secret-Stash-Kataloge.","Aggiorna i cataloghi Secret Stash.","Werkt Secret Stash-catalogi bij.","Secret Stash kataloglarını günceller."),
    R("Paths","Ścieżki","Rutas","Caminhos","Chemins","Pfade","Percorsi","Paden","Yollar"),
    R("Language","Język","Idioma","Idioma","Langue","Sprache","Lingua","Taal","Dil"),
    R("Credits","Podziękowania","Créditos","Créditos","Crédits","Danksagungen","Crediti","Credits","Katkılar"),
    R("OpenOrbis, LibOrbisPkg, Gontserrat font","OpenOrbis, LibOrbisPkg, Gontserrat font","OpenOrbis, LibOrbisPkg, Gontserrat font","OpenOrbis, LibOrbisPkg, Gontserrat font","OpenOrbis, LibOrbisPkg, Gontserrat font","OpenOrbis, LibOrbisPkg, Gontserrat font","OpenOrbis, LibOrbisPkg, Gontserrat font","OpenOrbis, LibOrbisPkg, Gontserrat font","OpenOrbis, LibOrbisPkg, Gontserrat font"),
    R("Working...","Pracuję...","Trabajando...","Trabalhando...","Traitement...","Arbeite...","Lavoro...","Bezig...","Çalışıyor..."),
    R("Stage","Etap","Fase","Etapa","Étape","Schritt","Fase","Fase","Aşama"),
    R("Connecting to the server","Łączenie z serwerem","Conectando al servidor","Conectando ao servidor","Connexion au serveur","Verbinde mit Server","Connessione al server","Verbinden met server","Sunucuya bağlanılıyor"),
    R("Downloading catalogs","Pobieranie katalogów","Descargando catálogos","Baixando catálogos","Téléchargement des catalogues","Lade Kataloge","Download cataloghi","Catalogi downloaden","Kataloglar indiriliyor"),
    R("Processing custom sources","Przetwarzanie własnych źródeł","Procesando fuentes propias","Processando fontes próprias","Traitement des sources","Verarbeite eigene Quellen","Elaborazione fonti","Eigen bronnen verwerken","Özel kaynaklar işleniyor"),
    R("Checking files","Sprawdzanie plików","Comprobando archivos","Verificando arquivos","Vérification des fichiers","Prüfe Dateien","Controllo file","Bestanden controleren","Dosyalar denetleniyor"),
    R("Checking app update","Sprawdzanie aktualizacji aplikacji","Comprobando actualización","Verificando atualização do app","Vérification de la mise à jour","Prüfe App-Update","Controllo aggiornamento app","App-update controleren","Uygulama güncellemesi denetleniyor"),
    R("Finalizing","Finalizowanie","Finalizando","Finalizando","Finalisation","Abschluss","Finalizzazione","Afronden","Tamamlanıyor"),
    R("Do not close the app.","Nie zamykaj aplikacji.","No cierres la app.","Não feche o app.","Ne fermez pas l'app.","App nicht schließen.","Non chiudere l'app.","Sluit de app niet.","Uygulamayı kapatmayın."),
    R("Downloading catalogs...","Pobieranie katalogów...","Descargando catálogos...","Baixando catálogos...","Téléchargement des catalogues...","Lade Kataloge...","Scarico i cataloghi...","Catalogus downloaden...","Kataloglar indiriliyor..."),
    R("DONE","GOTOWE","LISTO","PRONTO","TERMINÉ","FERTIG","FATTO","KLAAR","TAMAM"),
    R("WARNING","UWAGA","ATENCIÓN","ATENÇÃO","ATTENTION","ACHTUNG","ATTENZIONE","LET OP","UYARI"),
    R("Next: Secret Stash > Settings > Catalogs","Dalej: Secret Stash > Settings > Catalogs","Siguiente: Secret Stash > Settings > Catalogs","Próximo: Secret Stash > Settings > Catalogs","Suivant : Secret Stash > Settings > Catalogs","Weiter: Secret Stash > Settings > Catalogs","Poi: Secret Stash > Settings > Catalogs","Volgende: Secret Stash > Settings > Catalogs","Sonraki: Secret Stash > Settings > Catalogs"),
    R("Log: /data/SecretStashCatalogsUpdater/sscu.log","Log: /data/SecretStashCatalogsUpdater/sscu.log","Log: /data/SecretStashCatalogsUpdater/sscu.log","Log: /data/SecretStashCatalogsUpdater/sscu.log","Log : /data/SecretStashCatalogsUpdater/sscu.log","Log: /data/SecretStashCatalogsUpdater/sscu.log","Log: /data/SecretStashCatalogsUpdater/sscu.log","Log: /data/SecretStashCatalogsUpdater/sscu.log","Günlük: /data/SecretStashCatalogsUpdater/sscu.log"),
    R("Failed","Błąd","Error","Falha","Échec","Fehler","Errore","Mislukt","Hata"),
    R("App: up to date (%s)","Aplikacja: aktualna (%s)","App: actualizada (%s)","App: atualizado (%s)","App : à jour (%s)","App: aktuell (%s)","App: aggiornata (%s)","App: up-to-date (%s)","Uygulama: güncel (%s)"),
    R("App: no internet","Aplikacja: brak internetu","App: sin internet","App: sem internet","App : pas d'internet","App: kein Internet","App: nessun internet","App: geen internet","Uygulama: internet yok"),
    R("App: download failed (v%s)","Aplikacja: błąd pobierania (v%s)","App: error de descarga (v%s)","App: falha no download (v%s)","App : échec du téléchargement (v%s)","App: Download fehlgeschlagen (v%s)","App: download fallito (v%s)","App: download mislukt (v%s)","Uygulama: indirme hatası (v%s)"),
    R("App: wrong size (v%s)","Aplikacja: zły rozmiar (v%s)","App: tamaño incorrecto (v%s)","App: tamanho errado (v%s)","App : mauvaise taille (v%s)","App: falsche Größe (v%s)","App: dimensione errata (v%s)","App: verkeerde grootte (v%s)","Uygulama: yanlış boyut (v%s)"),
    R("App: wrong SHA-256 (v%s)","Aplikacja: zły SHA-256 (v%s)","App: SHA-256 incorrecto (v%s)","App: SHA-256 errado (v%s)","App : mauvais SHA-256 (v%s)","App: falsches SHA-256 (v%s)","App: SHA-256 errato (v%s)","App: verkeerde SHA-256 (v%s)","Uygulama: yanlış SHA-256 (v%s)"),
    R("App: not enough space (v%s)","Aplikacja: brak miejsca (v%s)","App: sin espacio (v%s)","App: sem espaço (v%s)","App : espace insuffisant (v%s)","App: kein Platz (v%s)","App: spazio insufficiente (v%s)","App: geen ruimte (v%s)","Uygulama: yetersiz alan (v%s)"),
    R("App: invalid PKG (v%s)","Aplikacja: zły PKG (v%s)","App: PKG no válido (v%s)","App: PKG inválido (v%s)","App : PKG invalide (v%s)","App: ungültiges PKG (v%s)","App: PKG non valido (v%s)","App: ongeldige PKG (v%s)","Uygulama: geçersiz PKG (v%s)"),
    R("App: v%s installs on close","Aplikacja: v%s po zamknięciu","App: v%s al cerrar","App: v%s ao fechar","App : v%s à la fermeture","App: v%s nach Schließen","App: v%s alla chiusura","App: v%s na sluiten","Uygulama: v%s kapanınca kurulur"),
    R("App: v%s saved to /data/pkg","Aplikacja: v%s w /data/pkg","App: v%s en /data/pkg","App: v%s em /data/pkg","App : v%s dans /data/pkg","App: v%s in /data/pkg","App: v%s in /data/pkg","App: v%s in /data/pkg","Uygulama: v%s /data/pkg içinde"),
    R("Already up to date","Aktualne","Ya actualizado","Já atualizado","Déjà à jour","Schon aktuell","Già aggiornato","Al up-to-date","Zaten güncel"),
    R("Updated","Zaktualizowano","Actualizado","Atualizado","Mis à jour","Aktualisiert","Aggiornato","Bijgewerkt","Güncellendi"),
    R("Secret Stash Catalogs Updater v%s\n\nUpdate catalogs and check for app updates.\n\nX Continue","Secret Stash Catalogs Updater v%s\n\nZaktualizuj katalogi i sprawdź aktualizacje aplikacji.\n\nX Kontynuuj","Secret Stash Catalogs Updater v%s\n\nActualiza catálogos y comprueba actualizaciones de la app.\n\nX Continuar","Secret Stash Catalogs Updater v%s\n\nAtualize catálogos e verifique atualizações do app.\n\nX Continuar","Secret Stash Catalogs Updater v%s\n\nMettez à jour les catalogues et vérifiez les mises à jour.\n\nX Continuer","Secret Stash Catalogs Updater v%s\n\nKataloge aktualisieren und App-Updates prüfen.\n\nX Weiter","Secret Stash Catalogs Updater v%s\n\nAggiorna i cataloghi e controlla gli aggiornamenti.\n\nX Continua","Secret Stash Catalogs Updater v%s\n\nCatalogus bijwerken en app-updates controleren.\n\nX Doorgaan","Secret Stash Catalogs Updater v%s\n\nKatalogları güncelle ve uygulama güncellemelerini denetle.\n\nX Devam"),
    R("Done.\n\n%s\n%s\n\nX Close","Gotowe.\n\n%s\n%s\n\nX Zamknij","Listo.\n\n%s\n%s\n\nX Cerrar","Concluído.\n\n%s\n%s\n\nX Fechar","Terminé.\n\n%s\n%s\n\nX Fermer","Fertig.\n\n%s\n%s\n\nX Schließen","Fatto.\n\n%s\n%s\n\nX Chiudi","Klaar.\n\n%s\n%s\n\nX Sluiten","Tamam.\n\n%s\n%s\n\nX Kapat"),
    R("Done: ok=%d, fail=%d","Gotowe: ok=%d, błąd=%d","Listo: ok=%d, fallos=%d","Concluído: ok=%d, falhas=%d","Terminé : ok=%d, échecs=%d","Fertig: ok=%d, Fehler=%d","Fatto: ok=%d, errori=%d","Klaar: ok=%d, fouten=%d","Tamam: ok=%d, hata=%d"),
    R("Links: %d","Linki: %d","Enlaces: %d","Links: %d","Liens : %d","Links: %d","Link: %d","Links: %d","Bağlantılar: %d"),
    R("Packages: %d","Pakiety: %d","Paquetes: %d","Pacotes: %d","Paquets : %d","Pakete: %d","Pacchetti: %d","Pakketten: %d","Paketler: %d"),
    R("Logs: %d lines","Logi: %d linii","Registros: %d líneas","Logs: %d linhas","Journaux : %d lignes","Protokolle: %d Zeilen","Log: %d righe","Logboeken: %d regels","Kayıtlar: %d satır"),
    R("Language: %s","Język: %s","Idioma: %s","Idioma: %s","Langue : %s","Sprache: %s","Lingua: %s","Taal: %s","Dil: %s"),
    R("No packages","Brak paczek","Sin paquetes","Sem pacotes","Aucun paquet","Keine Pakete","Nessun pacchetto","Geen pakketten","Paket yok"),
    R("Info","Info","Info","Info","Infos","Info","Info","Info","Bilgi"),
    R("A link is a URL or file path to a catalog .json file.","Link to URL lub ścieżka do pliku .json katalogu.","Un enlace es una URL o ruta a un archivo .json.","Um link é uma URL ou caminho para um arquivo .json.","Un lien est une URL ou un chemin vers un fichier .json.","Ein Link ist eine URL oder ein Pfad zu einer .json-Datei.","Un link è un URL o percorso a un file .json.","Een link is een URL of pad naar een .json-bestand.","Bağlantı, bir .json kataloğuna URL veya dosya yoludur."),
    R("Added.","Dodano.","Añadido.","Adicionado.","Ajouté.","Hinzugefügt.","Aggiunto.","Toegevoegd.","Eklendi."),
    R("https://.../my.json or /data/...json","https://.../moj.json lub /data/...json","https://.../mi.json o /data/...json","https://.../meu.json ou /data/...json","https://.../mon.json ou /data/...json","https://.../meine.json oder /data/...json","https://.../mio.json o /data/...json","https://.../mijn.json of /data/...json","https://.../benim.json veya /data/...json"),
    R("Cannot read: %s","Nie można odczytać: %s","No se puede leer: %s","Não é possível ler: %s","Lecture impossible : %s","Kann nicht lesen: %s","Impossibile leggere: %s","Kan niet lezen: %s","Okunamadı: %s"),
    R("Move","Ruch","Mover","Mover","Déplacer","Bewegen","Muovi","Verplaatsen","Hareket"),
    R("Open","Otwórz","Abrir","Abrir","Ouvrir","Öffnen","Apri","Openen","Aç"),
    R("Show JSON","Pokaż JSON","Ver JSON","Ver JSON","Voir JSON","JSON anzeigen","Mostra JSON","JSON tonen","JSON göster"),
    R("View example JSON","Zobacz przykładowy JSON","Ver JSON de ejemplo","Ver JSON de exemplo","Voir un exemple JSON","Beispiel-JSON ansehen","Vedi esempio JSON","Voorbeeld-JSON bekijken","Örnek JSON'u gör"),
    R("Back: details","Wstecz: szczegóły","Atrás: detalles","Voltar: detalhes","Retour : détails","Zurück: Details","Indietro: dettagli","Terug: details","Geri: ayrıntılar"),
    R("Back: Add catalog","Wstecz: Dodaj katalog","Atrás: Añadir catálogo","Voltar: Adicionar catálogo","Retour : Ajouter un catalogue","Zurück: Katalog hinzufügen","Indietro: Aggiungi catalogo","Terug: Catalogus toevoegen","Geri: Katalog ekle"),
    R("Start update","Rozpocznij aktualizację","Iniciar actualización","Iniciar atualização","Lancer la mise à jour","Update starten","Avvia aggiornamento","Update starten","Güncellemeyi başlat"),
    R("Tab","Karta","Pestaña","Aba","Onglet","Tab","Scheda","Tab","Sekme"),
    R("Scroll","Przewiń","Desplazar","Rolar","Défiler","Scrollen","Scorri","Scrollen","Kaydır"),
    R("Catalogs","Katalogi","Catálogos","Catálogos","Catalogues","Kataloge","Cataloghi","Catalogi","Kataloglar"),
    R("JSON","JSON","JSON","JSON","JSON","JSON","JSON","JSON","JSON"),
    R("Secret Stash: ready","Secret Stash: gotowe","Secret Stash: listo","Secret Stash: pronto","Secret Stash : prêt","Secret Stash: bereit","Secret Stash: pronto","Secret Stash: klaar","Secret Stash: hazır"),
    R("Secret Stash: not found","Secret Stash: nie znaleziono","Secret Stash: no encontrado","Secret Stash: não encontrado","Secret Stash : introuvable","Secret Stash: nicht gefunden","Secret Stash: non trovato","Secret Stash: niet gevonden","Secret Stash: bulunamadı"),
    R("Open Secret Stash once, then update.","Otwórz raz Secret Stash, potem zaktualizuj.","Abre Secret Stash una vez y actualiza.","Abra o Secret Stash uma vez e atualize.","Ouvrez Secret Stash une fois, puis mettez à jour.","Öffne Secret Stash einmal, dann aktualisieren.","Apri Secret Stash una volta, poi aggiorna.","Open Secret Stash één keer en werk bij.","Secret Stash'i bir kez açın, sonra güncelleyin."),
    R("Catalogs: %d active","Katalogi: %d aktywne","Catálogos: %d activos","Catálogos: %d ativos","Catalogues : %d actifs","Kataloge: %d aktiv","Cataloghi: %d attivi","Catalogi: %d actief","Kataloglar: %d etkin"),
    R("Last update: %s · OK","Ostatnia aktualizacja: %s · OK","Última actualización: %s · OK","Última atualização: %s · OK","Dernière mise à jour : %s · OK","Letzte Aktualisierung: %s · OK","Ultimo aggiornamento: %s · OK","Laatste update: %s · OK","Son güncelleme: %s · OK"),
    R("Last update: %s · Warning","Ostatnia aktualizacja: %s · Uwaga","Última actualización: %s · Aviso","Última atualização: %s · Aviso","Dernière mise à jour : %s · Attention","Letzte Aktualisierung: %s · Warnung","Ultimo aggiornamento: %s · Avviso","Laatste update: %s · Let op","Son güncelleme: %s · Uyarı"),
    R("Update catalogs","Aktualizuj katalogi","Actualizar catálogos","Atualizar catálogos","Mettre à jour les catalogues","Kataloge aktualisieren","Aggiorna cataloghi","Catalogi bijwerken","Katalogları güncelle"),
    R("Download fresh catalogs and check for app updates.","Pobierz nowe katalogi i sprawdź aktualizacje aplikacji.","Descarga catálogos nuevos y comprueba actualizaciones.","Baixe catálogos novos e verifique atualizações.","Téléchargez les catalogues et vérifiez les mises à jour.","Neue Kataloge laden und App-Updates prüfen.","Scarica cataloghi nuovi e controlla aggiornamenti.","Download nieuwe catalogi en controleer updates.","Yeni katalogları indir ve güncellemeleri denetle."),
    R("1. Catalogs > Add catalog","1. Katalogi > Dodaj katalog","1. Catálogos > Añadir catálogo","1. Catálogos > Adicionar catálogo","1. Catalogues > Ajouter un catalogue","1. Kataloge > Katalog hinzufügen","1. Cataloghi > Aggiungi catalogo","1. Catalogi > Catalogus toevoegen","1. Kataloglar > Katalog ekle"),
    R("2. Update catalogs, then Secret Stash > Settings > Catalogs","2. Zaktualizuj katalogi, potem Secret Stash > Settings > Catalogs","2. Actualiza catálogos y abre Secret Stash > Settings > Catalogs","2. Atualize catálogos e abra Secret Stash > Settings > Catalogs","2. Mettez à jour les catalogues puis Secret Stash > Settings > Catalogs","2. Kataloge aktualisieren, dann Secret Stash > Settings > Catalogs","2. Aggiorna i cataloghi poi Secret Stash > Settings > Catalogs","2. Werk catalogi bij en open Secret Stash > Settings > Catalogs","2. Katalogları güncelleyin, sonra Secret Stash > Settings > Catalogs"),
    R("Update source","Źródło aktualizacji","Fuente de actualización","Fonte de atualização","Source de mise à jour","Update-Quelle","Fonte aggiornamenti","Updatebron","Güncelleme kaynağı"),
    R("Change","Zmień","Cambiar","Alterar","Changer","Ändern","Cambia","Wijzig","Değiştir"),
    R("Reset","Resetuj","Restablecer","Redefinir","Réinitialiser","Zurücksetzen","Ripristina","Resetten","Sıfırla"),
    R("Saved.","Zapisano.","Guardado.","Salvo.","Enregistré.","Gespeichert.","Salvato.","Opgeslagen.","Kaydedildi."),
    R("Reset.","Zresetowano.","Restablecido.","Redefinido.","Réinitialisé.","Zurückgesetzt.","Ripristinato.","Gereset.","Sıfırlandı."),
    R("Change update source","Zmień źródło aktualizacji","Cambiar fuente de actualización","Alterar fonte de atualização","Changer la source de mise à jour","Update-Quelle ändern","Cambia fonte aggiornamenti","Updatebron wijzigen","Güncelleme kaynağını değiştir"),
    R("https://example.org/sscu","https://example.org/sscu","https://example.org/sscu","https://example.org/sscu","https://example.org/sscu","https://example.org/sscu","https://example.org/sscu","https://example.org/sscu","https://example.org/sscu"),
    R("Use http:// or https://","Użyj http:// lub https://","Usa http:// o https://","Use http:// ou https://","Utilisez http:// ou https://","Nutze http:// oder https://","Usa http:// o https://","Gebruik http:// of https://","http:// veya https:// kullanın"),
    R("Add from phone","Dodaj z telefonu","Añadir desde el teléfono","Adicionar do celular","Ajouter depuis le téléphone","Vom Handy hinzufügen","Aggiungi dal telefono","Toevoegen vanaf telefoon","Telefondan ekle"),
    R("Scan to add link or JSON","Zeskanuj aby dodać link lub JSON","Escanea para añadir enlace o JSON","Escaneie para adicionar link ou JSON","Scannez pour ajouter un lien ou un JSON","Scannen für Link oder JSON","Scansiona per aggiungere link o JSON","Scan om link of JSON toe te voegen","Bağlantı veya JSON eklemek için tarayın"),
    R("Same Wi-Fi as PS4","Ta sama sieć Wi-Fi co PS4","Misma Wi-Fi que la PS4","Mesmo Wi-Fi do PS4","Même Wi-Fi que la PS4","Gleiches WLAN wie PS4","Stesso Wi-Fi della PS4","Zelfde wifi als PS4","PS4 ile aynı Wi-Fi"),
    R("No LAN connection","Brak połączenia z siecią LAN","Sin conexión LAN","Sem conexão LAN","Pas de connexion LAN","Keine LAN-Verbindung","Nessuna connessione LAN","Geen LAN-verbinding","LAN bağlantısı yok"),
    R("Phone server unavailable","Serwer telefonu niedostępny","Servidor del teléfono no disponible","Servidor do celular indisponível","Serveur téléphone indisponible","Handy-Server nicht verfügbar","Server telefono non disponibile","Telefoonserver niet beschikbaar","Telefon sunucusu kullanılamıyor"),
    R("Link added.","Dodano link.","Enlace añadido.","Link adicionado.","Lien ajouté.","Link hinzugefügt.","Link aggiunto.","Link toegevoegd.","Bağlantı eklendi."),
    R("Set lan_ip in config.txt","Ustaw lan_ip w config.txt","Define lan_ip en config.txt","Defina lan_ip em config.txt","Définissez lan_ip dans config.txt","lan_ip in config.txt setzen","Imposta lan_ip in config.txt","Stel lan_ip in config.txt in","config.txt içine lan_ip yazın"),
    R("1. Get a catalog link or JSON.","1. Zdobądź link do katalogu lub JSON.","1. Consigue un enlace o JSON del catálogo.","1. Obtenha um link ou JSON do catálogo.","1. Obtenez un lien ou un JSON de catalogue.","1. Katalog-Link oder JSON besorgen.","1. Ottieni un link o JSON del catalogo.","1. Haal een cataloguslink of JSON.","1. Katalog bağlantısı veya JSON alın."),
    R("2. Send it here.","2. Wyślij to tutaj.","2. Envíalo aquí.","2. Envie aqui.","2. Envoyez-le ici.","2. Hierher senden.","2. Invia qui.","2. Stuur het hierheen.","2. Buraya gönderin."),
    R("3. Update catalogs.","3. Zaktualizuj katalogi.","3. Actualizar catálogos.","3. Atualizar catálogos.","3. Mettre à jour les catalogues.","3. Kataloge aktualisieren.","3. Aggiorna cataloghi.","3. Catalogi bijwerken.","3. Katalogları güncelle."),
    R("Catalog JSON added.","Dodano katalog JSON.","Catálogo JSON añadido.","Catálogo JSON adicionado.","Catalogue JSON ajouté.","Katalog-JSON hinzugefügt.","Catalogo JSON aggiunto.","Catalogus-JSON toegevoegd.","Katalog JSON eklendi."),
    R("Update","Aktualizuj","Actualizar","Atualizar","Mettre à jour","Aktualisieren","Aggiorna","Bijwerken","Güncelle"),
    R("Manage catalogs","Zarządzaj katalogami","Gestionar catálogos","Gerenciar catálogos","Gérer les catalogues","Kataloge verwalten","Gestisci cataloghi","Catalogi beheren","Katalogları yönet"),
    R("Active","Aktywne","Activos","Ativos","Actifs","Aktiv","Attivi","Actief","Etkin"),
    R("Disabled","Wyłączone","Desactivados","Desativados","Désactivés","Deaktiviert","Disabilitati","Uitgeschakeld","Devre dışı"),
    R("Remove","Usuń","Quitar","Remover","Retirer","Entfernen","Rimuovi","Verwijderen","Kaldır"),
    R("Restore","Przywróć","Restaurar","Restaurar","Restaurer","Wiederherstellen","Ripristina","Herstellen","Geri yükle"),
    R("Removed.","Usunięto.","Quitado.","Removido.","Retiré.","Entfernt.","Rimosso.","Verwijderd.","Kaldırıldı."),
    R("Restored.","Przywrócono.","Restaurado.","Restaurado.","Restauré.","Wiederhergestellt.","Ripristinato.","Hersteld.","Geri yüklendi."),
    R("No disabled catalogs.","Brak wyłączonych katalogów.","Sin catálogos desactivados.","Sem catálogos desativados.","Aucun catalogue désactivé.","Keine deaktivierten Kataloge.","Nessun catalogo disabilitato.","Geen uitgeschakelde catalogi.","Devre dışı katalog yok."),
    R("Disable","Wyłącz","Desactivar","Desativar","Désactiver","Deaktivieren","Disabilita","Uitschakelen","Devre dışı bırak"),
    R("Activate","Aktywuj","Activar","Ativar","Activer","Aktivieren","Attiva","Activeren","Etkinleştir"),
    R("Disabled.","Wyłączono.","Desactivado.","Desativado.","Désactivé.","Deaktiviert.","Disabilitato.","Uitgeschakeld.","Devre dışı bırakıldı."),
    R("Activated.","Aktywowano.","Activado.","Ativado.","Activé.","Aktiviert.","Attivato.","Geactiveerd.","Etkinleştirildi."),
    R("Hold Remove","Przytrzymaj: Usuń","Mantén: Quitar","Segure: Remover","Maintenir : Retirer","Halten: Entfernen","Tieni: Rimuovi","Houd: Verwijderen","Basılı tut: Kaldır"),
    R("Hold Triangle to remove","Przytrzymaj Trójkąt, aby usunąć","Mantén Triángulo para quitar","Segure Triângulo para remover","Maintenez Triangle pour retirer","Dreieck halten zum Entfernen","Tieni Triangolo per rimuovere","Houd Driehoek vast om te verwijderen","Kaldırmak için Üçgen'i basılı tut"),
    R("Catalogs > Add catalog","Katalogi > Dodaj katalog","Catálogos > Añadir catálogo","Catálogos > Adicionar catálogo","Catalogues > Ajouter un catalogue","Kataloge > Katalog hinzufügen","Cataloghi > Aggiungi catalogo","Catalogi > Catalogus toevoegen","Kataloglar > Katalog ekle"),
    R("Secret Stash: found","Secret Stash: znaleziono","Secret Stash: encontrado","Secret Stash: encontrado","Secret Stash: trouvé","Secret Stash: gefunden","Secret Stash: trovato","Secret Stash: gevonden","Secret Stash: bulundu"),
    R("Secret Stash: %s","Secret Stash: %s","Secret Stash: %s","Secret Stash: %s","Secret Stash : %s","Secret Stash: %s","Secret Stash: %s","Secret Stash: %s","Secret Stash: %s"),
    R("version unknown","wersja nieznana","versión desconocida","versão desconhecida","version inconnue","Version unbekannt","versione sconosciuta","versie onbekend","sürüm bilinmiyor"),
    R("Path: %s","Ścieżka: %s","Ruta: %s","Caminho: %s","Chemin : %s","Pfad: %s","Percorso: %s","Pad: %s","Yol: %s"),
    R("Bootstrap","Bootstrap","Bootstrap","Bootstrap","Bootstrap","Bootstrap","Bootstrap","Bootstrap","Bootstrap"),
};

static char g_tr_store[K_COUNT][640];
static const char *g_tr[K_COUNT];

#define T(k) (g_tr[(k)])

static void tr_init(void)
{
    for (int k = 0; k < K_COUNT; ++k) {
        const char *p = ROW_DATA[k];
        for (int l = 0; l < L_COUNT; ++l) {
            const char *sep = strchr(p, 0x1f);
            size_t len = sep ? (size_t)(sep - p) : strlen(p);
            if (len >= sizeof(g_tr_store[0])) len = sizeof(g_tr_store[0]) - 1;
            if (l == g_lang) {
                memcpy(g_tr_store[k], p, len);
                g_tr_store[k][len] = 0;
                g_tr[k] = g_tr_store[k];
            }
            if (!sep) break;
            p = sep + 1;
        }
    }
}

/* ------------------------------------------------------------------ */
/* Palette                                                             */
/* ------------------------------------------------------------------ */

static const Color COL_BG        = { 10, 21, 38 };
static const Color COL_HEADER    = { 12, 23, 41 };
static const Color COL_SIDEBAR   = { 10, 20, 36 };
static const Color COL_CARD      = { 18, 34, 56 };
static const Color COL_CARD_HI   = { 24, 44, 70 };
static const Color COL_SEL       = { 22, 42, 68 };
static const Color COL_BORDER    = { 34, 58, 92 };
static const Color COL_ACCENT    = { 56, 189, 248 };
static const Color COL_ACCENT2   = { 125, 196, 245 };
static const Color COL_TEXT      = { 238, 244, 251 };
static const Color COL_TEXT2     = { 169, 189, 216 };
static const Color COL_MUTED     = { 122, 143, 172 };
static const Color COL_OK        = { 34, 197, 94 };
static const Color COL_WARN      = { 245, 158, 11 };
static const Color COL_FAIL      = { 239, 68, 68 };
static const Color COL_BLACK     = { 10, 21, 38 };
static const Color COL_CODE_BG   = { 8, 17, 30 };
static const Color COL_CODE_TEXT = { 214, 230, 255 };
static const Color COL_KEYCAP    = { 28, 39, 64 };
static const Color COL_KEY_BORDER= { 52, 70, 102 };
static const Color COL_BTN_X     = { 160, 205, 255 };
static const Color COL_BTN_O     = { 255, 110, 130 };
static const Color COL_BTN_SQ    = { 224, 140, 255 };
static const Color COL_BTN_TRI   = { 90, 220, 140 };
static const Color COL_DPAD      = { 190, 205, 230 };

/* Secret Stash-like top tabs layout */
static const int UI_TOPBAR_H = 88;
static const int UI_TABS_Y = 88;
static const int UI_TABS_H = 64;
static const int UI_FOOTER_Y = 1000;
static const int UI_FOOTER_H = 80;
static const int CX = 100;      /* content left, 1720px max width */
static const int CW = 1720;
static const int CT = 284;      /* content top */
static const int CB = 984;      /* content bottom */
static const int CH = 700;      /* content height */

enum Screen {
    SCR_DASHBOARD = 0,
    SCR_PKG_CATALOGS,
    SCR_PKG_LIST,
    SCR_PKG_DETAIL,
    SCR_SOURCES,
    SCR_INPUT,
    SCR_LOGS,
    SCR_CHECKS,
    SCR_ABOUT,
    SCR_EXIT,
    SCR_RESULT,
    SCR_SYNCING,
    SCR_INFO,
    SCR_PKG_JSON,
    SCR_JSON_EXAMPLE,
    SCR_CAT_MGR,
};

static int g_screen = SCR_DASHBOARD;
static int g_menu_sel = 0;
static int g_info_sel = 0;
static const int MENU_COUNT = 4;
/* 0 update, 1 packages, 2 sources, 3 info (About/Checks/Logs) */

static char g_status[300] = "";
static char g_base_url[256] = SSCU_DEFAULT_BASE_URL;
static char g_mirror_url[256] = "";
static char g_config_source[16] = "default";
static char g_bootstrap_source[16] = "none";
static char g_bootstrap_type[16] = "DEFAULT";
static char g_bootstrap_target[512] = SSCU_DEFAULT_BASE_URL;

static std::vector<std::string> g_log_lines;
static int g_log_scroll = 0;
static const int LOG_VISIBLE = 25;

static SscuSyncResult g_checks_res;
static int g_checks_scroll = 0;
static const int CHECKS_VISIBLE = 10;

static int g_info_scroll = 0;
static std::vector<std::string> g_pkg_json_lines;
static int g_pkg_json_scroll = 0;
static std::vector<std::string> g_example_lines;
static int g_example_scroll = 0;

static SscuSyncResult g_last_result;
static bool g_has_result = false;
static char g_sync_msg[300] = "";
static int g_sync_pct = 0;
static int g_sync_stage = 0;
static char g_sync_stage_msg[160] = "";

/* Packages browser */
static PackageIndex g_pkg_idx;
static bool g_pkg_loaded = false;
static int g_pkg_cat_sel = 0; /* 0 = all catalogs, n = catalogs[n-1] */
static int g_pkg_filter = -1; /* catalog index or -1 all */
static std::vector<int> g_pkg_visible;
static int g_pkg_sel = 0;
static int g_pkg_scroll = 0;
static const int PKG_VISIBLE = 10;
struct DetailLine { std::string text; Color color; };
static std::vector<DetailLine> g_detail_lines;
static int g_detail_scroll = 0;
static int g_detail_pkg = -1;

/* Catalog manager */
struct CatMgrItem {
    std::string name;
    unsigned long long size = 0;
    int packages = -1; /* -1 = unknown/unreadable */
};
static std::vector<CatMgrItem> g_mgr_active;
static std::vector<CatMgrItem> g_mgr_disabled;
static std::map<std::string, long long> g_catalog_times;
static int g_mgr_sel = 0;
static int g_mgr_scroll_a = 0;
static int g_mgr_scroll_d = 0;
static const int MGR_ACTIVE_VISIBLE = 5;
static const int MGR_DISABLED_VISIBLE = 4;
static bool g_mgr_hold_active = false;
static int g_mgr_hold_idx = -1;
static uint64_t g_mgr_hold_start_ms = 0;
static float g_mgr_hold_progress = 0.0f;
static const uint64_t MGR_REMOVE_HOLD_MS = 1000;

/* Sources */
static std::vector<std::string> g_sources;
static std::vector<std::string> g_source_labels;
static int g_sources_sel = 0;
static int g_sources_scroll = 0;
static const int SOURCES_VISIBLE = 3;
static std::string g_sync_kv_buf;

/* Input keyboard */
static std::string g_input_text;
static int g_kb_row = 0;
static int g_kb_col = 0;
static int g_kb_mode = 0; /* 0 = add link, 1 = edit update source */
static std::string g_input_error;

/* Phone server QR code cache */
static uint8_t g_qr_buf[qrcodegen_BUFFER_LEN_MAX];
static uint8_t g_qr_temp[qrcodegen_BUFFER_LEN_MAX];
static char g_qr_cache_url[96] = "";
static int g_qr_size = 0;
static bool g_qr_ok = false;

static void ensure_qr(const char *url)
{
    if (!url) return;
    if (strcmp(g_qr_cache_url, url) == 0) return;
    snprintf(g_qr_cache_url, sizeof(g_qr_cache_url), "%s", url);
    g_qr_ok = qrcodegen_encodeText(url, g_qr_temp, g_qr_buf,
                                   qrcodegen_Ecc_LOW, qrcodegen_VERSION_MIN,
                                   qrcodegen_VERSION_MAX, qrcodegen_Mask_AUTO,
                                   true);
    g_qr_size = g_qr_ok ? qrcodegen_getSize(g_qr_buf) : 0;
    sscu_log(g_qr_ok ? "INFO" : "WARN", "qr modules=%d url=%s", g_qr_size, url);
}

/* Frame timing */
static uint64_t g_frames = 0;
static uint64_t g_worst_ms = 0;
static uint64_t g_worst_draw_ms = 0;

/* ------------------------------------------------------------------ */
/* Helpers                                                             */
/* ------------------------------------------------------------------ */

static uint64_t ui_now_ms(void)
{
    static uint64_t freq = 0;
    if (freq == 0) freq = sceKernelGetProcessTimeCounterFrequency();
    uint64_t cnt = sceKernelGetProcessTimeCounter();
    if (freq == 0) return cnt;
    return (cnt / freq) * 1000ull + ((cnt % freq) * 1000ull) / freq;
}

static void set_status(const char *s)
{
    snprintf(g_status, sizeof(g_status), "%s", s ? s : "");
}

static void tr_set_language(int lang)
{
    if (lang < 0 || lang >= L_COUNT) lang = L_EN;
    g_lang = lang;
    tr_init();
}

static void draw_right(const char *txt, FT_Face face, int rightX, int y, Color c)
{
    int w = g_scene->MeasureText(txt, face);
    g_scene->DrawText(txt, face, rightX - w, y, c);
}

static std::string truncate_width(const std::string &s, FT_Face face, int maxW)
{
    if (g_scene->MeasureText(s.c_str(), face) <= maxW) return s;
    std::string out = s;
    while (!out.empty()) {
        while (!out.empty() && ((unsigned char)out.back() & 0xC0) == 0x80)
            out.pop_back();
        if (!out.empty()) out.pop_back();
        std::string probe = out + "...";
        if (g_scene->MeasureText(probe.c_str(), face) <= maxW) return probe;
    }
    return "...";
}

static int draw_wrapped(const char *text, FT_Face face, int x, int y,
                        int maxW, Color c, int maxLines)
{
    if (!text || !face) return y;
    int lineH = g_scene->LineHeight(face) + 8;
    int linesDrawn = 0;
    const char *p = text;
    while (linesDrawn < maxLines) {
        const char *nl = strchr(p, '\n');
        std::string para = nl ? std::string(p, (size_t)(nl - p)) : std::string(p);
        std::string line;
        size_t i = 0;
        while (i <= para.size() && linesDrawn < maxLines) {
            size_t sp = para.find(' ', i);
            std::string word = (sp == std::string::npos) ? para.substr(i)
                                                         : para.substr(i, sp - i);
            std::string candidate = line.empty() ? word : line + " " + word;
            if (!line.empty() && g_scene->MeasureText(candidate.c_str(), face) > maxW) {
                g_scene->DrawText(line.c_str(), face, x, y, c);
                y += lineH;
                linesDrawn++;
                line = word;
            } else {
                line = candidate;
            }
            if (sp == std::string::npos) break;
            i = sp + 1;
        }
        if (linesDrawn < maxLines && !line.empty()) {
            g_scene->DrawText(line.c_str(), face, x, y, c);
            y += lineH;
            linesDrawn++;
        }
        if (!nl) break;
        p = nl + 1;
        if (*p == 0) break;
    }
    return y;
}

static std::vector<std::string> wrap_lines(const std::string &text, FT_Face face, int maxW)
{
    std::vector<std::string> out;
    int dummy = g_scene->LineHeight(face) + 8;
    (void)dummy;
    const char *p = text.c_str();
    while (*p || out.empty()) {
        const char *nl = strchr(p, '\n');
        std::string para = nl ? std::string(p, (size_t)(nl - p)) : std::string(p);
        std::string line;
        size_t i = 0;
        while (i <= para.size()) {
            size_t sp = para.find(' ', i);
            std::string word = (sp == std::string::npos) ? para.substr(i)
                                                         : para.substr(i, sp - i);
            std::string cand = line.empty() ? word : line + " " + word;
            if (!line.empty() && g_scene->MeasureText(cand.c_str(), face) > maxW) {
                out.push_back(line);
                line = word;
            } else {
                line = cand;
            }
            if (sp == std::string::npos) break;
            i = sp + 1;
        }
        if (!line.empty()) out.push_back(line);
        if (!nl) break;
        p = nl + 1;
        if (*p == 0) break;
    }
    if (out.empty()) out.push_back("");
    return out;
}

static void format_size(unsigned long long bytes, char *out, size_t outsz)
{
    if (bytes >= 1024ull * 1024ull * 1024ull)
        snprintf(out, outsz, "%.2f GB", (double)bytes / (1024.0 * 1024.0 * 1024.0));
    else if (bytes >= 1024ull * 1024ull)
        snprintf(out, outsz, "%.1f MB", (double)bytes / (1024.0 * 1024.0));
    else if (bytes >= 1024ull)
        snprintf(out, outsz, "%.1f KB", (double)bytes / 1024.0);
    else
        snprintf(out, outsz, "%llu B", bytes);
}

static void format_time(long long t, char *out, size_t outsz)
{
    if (t <= 0) {
        snprintf(out, outsz, "-");
        return;
    }
    long long secs = (long long)t;
    long long days = secs / 86400;
    int rem = (int)(secs % 86400);
    long long z = days + 719468;
    long long era = (z >= 0 ? z : z - 146096) / 146097;
    unsigned doe = (unsigned)(z - era * 146097);
    unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    long long y = (long long)yoe + era * 400;
    unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    unsigned mp = (5 * doy + 2) / 153;
    unsigned d = doy - (153 * mp + 2) / 5 + 1;
    unsigned m = mp < 10 ? mp + 3 : mp - 9;
    if (m <= 2) y++;
    int hh = rem / 3600, mm = (rem % 3600) / 60;
    snprintf(out, outsz, "%04lld-%02u-%02u %02d:%02d", y, m, d, hh, mm);
}

static std::string get_kv(const char *buf, const char *key)
{
    if (!buf || !key) return "";
    size_t klen = strlen(key);
    const char *p = buf;
    while (*p) {
        const char *eol = strchr(p, '\n');
        size_t len = eol ? (size_t)(eol - p) : strlen(p);
        if (len > klen && strncmp(p, key, klen) == 0 && p[klen] == '=') {
            std::string val(p + klen + 1, len - klen - 1);
            if (!val.empty() && val.back() == '\r') val.pop_back();
            return val;
        }
        if (!eol) break;
        p = eol + 1;
    }
    return "";
}

static void refresh_config_summary(void)
{
    char manifest_url[512];
    sscu_resolve_config(g_base_url, sizeof(g_base_url), g_mirror_url,
                        sizeof(g_mirror_url), manifest_url, sizeof(manifest_url),
                        g_config_source, sizeof(g_config_source),
                        g_bootstrap_source, sizeof(g_bootstrap_source), 0);
    sscu_bootstrap_source_info(g_config_source, g_bootstrap_source,
                               g_bootstrap_type, sizeof(g_bootstrap_type),
                               g_bootstrap_target, sizeof(g_bootstrap_target));
}

static const char *file_status_label(const char *s)
{
    if (strcmp(s, "unchanged") == 0) return T(K_CAT_UNCHANGED);
    if (strcmp(s, "updated") == 0 || strcmp(s, "remote") == 0) return T(K_CAT_UPDATED);
    return T(K_FAILED_L);
}

static Color file_status_color(const char *s)
{
    if (strcmp(s, "unchanged") == 0) return COL_ACCENT2;
    if (strcmp(s, "updated") == 0 || strcmp(s, "remote") == 0) return COL_OK;
    return COL_FAIL;
}

static std::string app_state_line(const SscuSyncResult *r)
{
    char line[400];
    switch (r->app_state) {
    case SSCU_APP_NONE:
        snprintf(line, sizeof(line), T(K_APP_CURRENT), SSCU_VERSION);
        break;
    case SSCU_APP_UNAVAILABLE:
        snprintf(line, sizeof(line), "%s", T(K_APP_NO_NET));
        break;
    case SSCU_APP_DOWNLOAD_FAILED:
        snprintf(line, sizeof(line), T(K_APP_DL_FAIL), r->remote_version);
        break;
    case SSCU_APP_SIZE_MISMATCH:
        snprintf(line, sizeof(line), T(K_APP_SIZE), r->remote_version);
        break;
    case SSCU_APP_HASH_MISMATCH:
        snprintf(line, sizeof(line), T(K_APP_HASH), r->remote_version);
        break;
    case SSCU_APP_NO_SPACE:
        snprintf(line, sizeof(line), T(K_APP_SPACE), r->remote_version);
        break;
    case SSCU_APP_BAD_MAGIC:
        snprintf(line, sizeof(line), T(K_APP_MAGIC), r->remote_version);
        break;
    case SSCU_APP_INSTALLED_PENDING:
        snprintf(line, sizeof(line), T(K_APP_PENDING), r->remote_version);
        break;
    case SSCU_APP_SAVED_TO_PKG:
    default:
        snprintf(line, sizeof(line), T(K_APP_SAVED), r->remote_version);
        break;
    }
    return std::string(line);
}

static Color app_state_color(const SscuSyncResult *r)
{
    switch (r->app_state) {
    case SSCU_APP_NONE:
    case SSCU_APP_INSTALLED_PENDING: return COL_OK;
    case SSCU_APP_UNAVAILABLE:
    case SSCU_APP_SAVED_TO_PKG: return COL_WARN;
    default: return COL_FAIL;
    }
}

static const char *kind_label(const std::string &kind)
{
    if (kind == "game") return T(K_KIND_GAME);
    if (kind == "update" || kind == "updates") return T(K_KIND_UPDATE);
    if (kind == "dlc") return T(K_KIND_DLC);
    if (kind == "app") return T(K_KIND_APP);
    return kind.empty() ? T(K_UNKNOWN) : kind.c_str();
}

static void set_language_and_save(int lang)
{
    lang %= L_COUNT;
    if (lang < 0) lang += L_COUNT;
    tr_set_language(lang);
    sscu_save_language(LANG_CODES[lang]);
    sscu_log("INFO", "ui language changed to %s", LANG_CODES[lang]);
    char st[160];
    snprintf(st, sizeof(st), T(K_FMT_LANG), LANG_NAMES[lang]);
    set_status(st);
    g_dirty = true;
}

/* ------------------------------------------------------------------ */
/* Icon drawing primitives                                             */
/* ------------------------------------------------------------------ */

enum ButtonIcon {
    BI_NONE = -1,
    BI_CROSS = 0,
    BI_CIRCLE,
    BI_SQUARE,
    BI_TRIANGLE,
    BI_L1R1,
    BI_DPAD_V,
    BI_DPAD_H,
    BI_DPAD_ALL,
};

static void draw_rect_outline(int x, int y, int w, int h, int t, Color c)
{
    if (w <= 0 || h <= 0 || t <= 0) return;
    if (t * 2 >= w || t * 2 >= h) {
        g_scene->DrawRectangle(x, y, w, h, c);
        return;
    }
    g_scene->DrawRectangle(x, y, w, t, c);
    g_scene->DrawRectangle(x, y + h - t, w, t, c);
    g_scene->DrawRectangle(x, y, t, h, c);
    g_scene->DrawRectangle(x + w - t, y, t, h, c);
}

static void draw_panel(int x, int y, int w, int h, Color fill)
{
    g_scene->DrawRectangle(x, y, w, h, fill);
    draw_rect_outline(x, y, w, h, 1, COL_BORDER);
}

static int button_icon_width(int kind)
{
    if (kind == BI_NONE) return 0;
    if (kind == BI_L1R1) return 68;
    return 32;
}

static void draw_keycap_text(const char *label, int x, int y, int w, int h,
                             Color fg)
{
    g_scene->DrawRoundedRect(x, y, w, h, 7, COL_KEYCAP);
    g_scene->DrawRoundedRectOutline(x, y, w, h, 7, COL_KEY_BORDER, 1);
    int tw = g_scene->MeasureText(label, g_fontTiny);
    g_scene->DrawText(label, g_fontTiny, x + (w - tw) / 2, y + h / 2 + 7, fg);
}

/* Draws a PS4-style button glyph with its badge. Returns the drawn width. */
static int draw_button_icon(int x, int cy, int kind)
{
    if (kind == BI_NONE) return 0;
    if (kind == BI_L1R1) {
        draw_keycap_text("L1", x, cy - 14, 32, 28, COL_TEXT);
        draw_keycap_text("R1", x + 36, cy - 14, 32, 28, COL_TEXT);
        return 68;
    }
    int cx = x + 16;
    g_scene->DrawCircle(cx, cy, 16, COL_KEYCAP);
    g_scene->DrawCircleOutline(cx, cy, 16, COL_KEY_BORDER, 1);
    switch (kind) {
    case BI_CROSS:
        g_scene->DrawLine(cx - 6, cy - 6, cx + 6, cy + 6, COL_BTN_X, 3);
        g_scene->DrawLine(cx - 6, cy + 6, cx + 6, cy - 6, COL_BTN_X, 3);
        break;
    case BI_CIRCLE:
        g_scene->DrawCircleOutline(cx, cy, 6, COL_BTN_O, 2);
        break;
    case BI_SQUARE:
        draw_rect_outline(cx - 6, cy - 6, 13, 13, 2, COL_BTN_SQ);
        break;
    case BI_TRIANGLE:
        g_scene->DrawTriangleOutline(cx, cy - 2, 7, COL_BTN_TRI, 2);
        break;
    case BI_DPAD_V:
        g_scene->DrawLine(cx - 4, cy - 4, cx, cy - 8, COL_DPAD, 2);
        g_scene->DrawLine(cx, cy - 8, cx + 4, cy - 4, COL_DPAD, 2);
        g_scene->DrawLine(cx - 4, cy + 4, cx, cy + 8, COL_DPAD, 2);
        g_scene->DrawLine(cx, cy + 8, cx + 4, cy + 4, COL_DPAD, 2);
        break;
    case BI_DPAD_H:
        g_scene->DrawLine(cx - 4, cy - 4, cx - 8, cy, COL_DPAD, 2);
        g_scene->DrawLine(cx - 8, cy, cx - 4, cy + 4, COL_DPAD, 2);
        g_scene->DrawLine(cx + 4, cy - 4, cx + 8, cy, COL_DPAD, 2);
        g_scene->DrawLine(cx + 8, cy, cx + 4, cy + 4, COL_DPAD, 2);
        break;
    case BI_DPAD_ALL:
        g_scene->DrawLine(cx - 3, cy - 4, cx, cy - 7, COL_DPAD, 2);
        g_scene->DrawLine(cx, cy - 7, cx + 3, cy - 4, COL_DPAD, 2);
        g_scene->DrawLine(cx - 3, cy + 4, cx, cy + 7, COL_DPAD, 2);
        g_scene->DrawLine(cx, cy + 7, cx + 3, cy + 4, COL_DPAD, 2);
        g_scene->DrawLine(cx - 4, cy - 3, cx - 7, cy, COL_DPAD, 2);
        g_scene->DrawLine(cx - 7, cy, cx - 4, cy + 3, COL_DPAD, 2);
        g_scene->DrawLine(cx + 4, cy - 3, cx + 7, cy, COL_DPAD, 2);
        g_scene->DrawLine(cx + 7, cy, cx + 4, cy + 3, COL_DPAD, 2);
        g_scene->DrawRectangle(cx - 1, cy - 1, 2, 2, COL_DPAD);
        break;
    default:
        break;
    }
    return 32;
}

/* ------------------------------------------------------------------ */
/* Rendering                                                           */
/* ------------------------------------------------------------------ */

static void clamp_scroll(int *scroll, int count, int visible);

static void render_now(void);

static const char *screen_title(void)
{
    switch (g_screen) {
    case SCR_DASHBOARD: return T(K_NAV_UPDATE);
    case SCR_INFO: return T(K_NAV_INFO);
    case SCR_PKG_CATALOGS: case SCR_PKG_LIST: case SCR_PKG_DETAIL: return T(K_PACKAGES);
    case SCR_PKG_JSON: return T(K_JSON);
    case SCR_CAT_MGR: return T(K_CATALOGS_WORD);
    case SCR_SOURCES: return T(K_SOURCES);
    case SCR_INPUT:
        return g_kb_mode == 1 ? T(K_EDIT_SOURCE_TITLE) : T(K_SOURCES);
    case SCR_JSON_EXAMPLE: return T(K_VIEW_EXAMPLE);
    case SCR_LOGS: return T(K_LOGS);
    case SCR_CHECKS: return T(K_CHECKS);
    case SCR_ABOUT: return T(K_ABOUT);
    case SCR_RESULT: return T(K_RESULT);
    case SCR_SYNCING: return T(K_SYNC);
    default: return T(K_NAV_UPDATE);
    }
}

static int tab_for_screen(void)
{
    switch (g_screen) {
    case SCR_PKG_CATALOGS: case SCR_PKG_LIST: case SCR_PKG_DETAIL:
    case SCR_PKG_JSON: return 1;
    case SCR_CAT_MGR: case SCR_SOURCES: case SCR_JSON_EXAMPLE: return 2;
    case SCR_INPUT: return g_kb_mode == 1 ? 3 : 2;
    case SCR_INFO: return 3;
    default: return 0;
    }
}

static std::string cat_breadcrumb_name(void)
{
    if (g_pkg_filter >= 0 && g_pkg_filter < (int)g_pkg_idx.catalogs.size())
        return g_pkg_idx.catalogs[g_pkg_filter].filename;
    return T(K_ALL_CATALOGS);
}

static std::string breadcrumb_text(void)
{
    std::string sep = " > ";
    switch (g_screen) {
    case SCR_PKG_LIST:
        return std::string(T(K_PACKAGES)) + sep + cat_breadcrumb_name();
    case SCR_PKG_DETAIL:
        return std::string(T(K_PACKAGES)) + sep + cat_breadcrumb_name() + sep +
               T(K_DETAILS);
    case SCR_PKG_JSON:
        return std::string(T(K_PACKAGES)) + sep + cat_breadcrumb_name() + sep +
               T(K_DETAILS) + sep + T(K_JSON);
    case SCR_CAT_MGR:
        return "";
    case SCR_SOURCES:
        return T(K_ADD_CATALOG_CRUMB);
    case SCR_INPUT:
        if (g_kb_mode == 1)
            return std::string(T(K_NAV_INFO)) + sep + T(K_EDIT_SOURCE_TITLE);
        return T(K_ADD_CATALOG_CRUMB);
    case SCR_JSON_EXAMPLE:
        return std::string(T(K_ADD_CATALOG_CRUMB)) + sep + T(K_VIEW_EXAMPLE);
    default:
        return "";
    }
}

struct LegendItem {
    int icon;
    const char *text;
};

static void draw_header(void)
{
    /* Top bar */
    g_scene->DrawRectangle(0, 0, FRAME_WIDTH, UI_TOPBAR_H, COL_HEADER);
    g_scene->DrawRectangle(0, UI_TOPBAR_H - 1, FRAME_WIDTH, 1, COL_BORDER);
    g_scene->DrawRoundedRect(CX, 22, 44, 44, 10, COL_CARD);
    g_scene->DrawRoundedRectOutline(CX, 22, 44, 44, 10, COL_BORDER, 1);
    int sw = g_scene->MeasureText("SS", g_fontSmall);
    g_scene->DrawText("SS", g_fontSmall, CX + 22 - sw / 2, 51, COL_ACCENT);
    g_scene->DrawText("Secret Stash Catalogs Updater", g_fontH2, CX + 60, 53, COL_TEXT);

    char ver[64];
    snprintf(ver, sizeof(ver), "v%s", SSCU_VERSION);
    draw_right(ver, g_fontH2, CX + CW, 50, COL_TEXT);
    const char *badge_src = "DEFAULT";
    if (strcmp(g_config_source, "local_config") == 0) badge_src = "CONFIG";
    else if (strcmp(g_config_source, "bootstrap_gist") == 0) badge_src = "GIST";
    else if (strcmp(g_config_source, "bootstrap_pages") == 0) badge_src = "PAGES";
    else if (strcmp(g_config_source, "bootstrap_local") == 0) badge_src = "LOCAL";
    char badge_txt[96];
    snprintf(badge_txt, sizeof(badge_txt), "%s: %s", T(K_SOURCE), badge_src);
    for (char *p = badge_txt; *p; ++p)
        if (*p >= 'a' && *p <= 'z') *p = (char)(*p - 'a' + 'A');
    draw_right(badge_txt, g_fontTiny, CX + CW, 76,
               strcmp(g_config_source, "default") == 0 ? COL_MUTED : COL_ACCENT2);

    /* Tabs row */
    g_scene->DrawRectangle(0, UI_TABS_Y, FRAME_WIDTH, UI_TABS_H, COL_SIDEBAR);
    g_scene->DrawRectangle(0, UI_TABS_Y + UI_TABS_H - 1, FRAME_WIDTH, 1, COL_BORDER);
    int active = tab_for_screen();
    const Key tabKeys[4] = { K_NAV_UPDATE, K_NAV_PACKAGES, K_CATALOGS_WORD, K_NAV_INFO };
    int tabW = 224;
    for (int i = 0; i < 4; ++i) {
        int x = CX + i * (tabW + 8);
        bool sel = (i == active);
        if (sel) {
            g_scene->DrawRoundedRect(x, UI_TABS_Y + 8, tabW, UI_TABS_H - 16, 8,
                                     COL_CARD);
            g_scene->DrawRoundedRectOutline(x, UI_TABS_Y + 8, tabW,
                                            UI_TABS_H - 16, 8, COL_BORDER, 1);
            g_scene->DrawRectangle(x + 18, UI_TABS_Y + UI_TABS_H - 4,
                                   tabW - 36, 3, COL_ACCENT);
            g_scene->DrawText(T(tabKeys[i]), g_fontNav, x + 24,
                              UI_TABS_Y + 43, COL_TEXT);
        } else {
            g_scene->DrawText(T(tabKeys[i]), g_fontNav, x + 24,
                              UI_TABS_Y + 43, COL_MUTED);
        }
    }
}

static void draw_footer(void)
{
    g_scene->DrawRectangle(0, UI_FOOTER_Y, FRAME_WIDTH, UI_FOOTER_H, COL_HEADER);
    g_scene->DrawRectangle(0, UI_FOOTER_Y, FRAME_WIDTH, 1, COL_BORDER);

    LegendItem items[6];
    int n = 0;
    switch (g_screen) {
    case SCR_DASHBOARD:
        items[n++] = { BI_CROSS, T(K_UPDATE) };
        items[n++] = { BI_L1R1, T(K_SWITCH_TAB) };
        break;
    case SCR_SYNCING:
        items[n++] = { BI_NONE, T(K_WORKING) };
        break;
    case SCR_RESULT:
        items[n++] = { BI_CIRCLE, T(K_RETURN_DASH) };
        break;
    case SCR_INFO:
        items[n++] = { BI_DPAD_V, T(K_SCROLL) };
        items[n++] = { BI_DPAD_H, T(K_LANGUAGE) };
        items[n++] = { BI_CROSS, T(K_CHANGE) };
        items[n++] = { BI_TRIANGLE, T(K_RESET) };
        items[n++] = { BI_SQUARE, T(K_REFRESH) };
        items[n++] = { BI_L1R1, T(K_SWITCH_TAB) };
        break;
    case SCR_SOURCES:
        items[n++] = { BI_DPAD_V, T(K_MOVE) };
        items[n++] = { BI_SQUARE, T(K_ADD) };
        items[n++] = { BI_TRIANGLE, T(K_DELETE) };
        items[n++] = { BI_CROSS, T(K_VIEW_EXAMPLE) };
        items[n++] = { BI_CIRCLE, T(K_BACK_CATALOGS) };
        items[n++] = { BI_L1R1, T(K_SWITCH_TAB) };
        break;
    case SCR_JSON_EXAMPLE:
        items[n++] = { BI_DPAD_V, T(K_MOVE) };
        items[n++] = { BI_CIRCLE, T(K_BACK_SOURCES) };
        items[n++] = { BI_L1R1, T(K_SWITCH_TAB) };
        break;
    case SCR_INPUT:
        items[n++] = { BI_DPAD_ALL, T(K_MOVE) };
        items[n++] = { BI_CROSS, T(K_SELECT) };
        items[n++] = { BI_CIRCLE, T(K_KB_CANCEL) };
        items[n++] = { BI_L1R1, T(K_SWITCH_TAB) };
        break;
    case SCR_PKG_CATALOGS:
        items[n++] = { BI_DPAD_V, T(K_MOVE) };
        items[n++] = { BI_CROSS, T(K_OPEN) };
        items[n++] = { BI_SQUARE, T(K_REFRESH) };
        items[n++] = { BI_L1R1, T(K_SWITCH_TAB) };
        break;
    case SCR_PKG_LIST:
        items[n++] = { BI_DPAD_V, T(K_MOVE) };
        items[n++] = { BI_CROSS, T(K_SELECT) };
        items[n++] = { BI_SQUARE, T(K_REFRESH) };
        items[n++] = { BI_CIRCLE, T(K_BACK_CATALOGS) };
        items[n++] = { BI_L1R1, T(K_SWITCH_TAB) };
        break;
    case SCR_PKG_DETAIL:
        items[n++] = { BI_DPAD_V, T(K_MOVE) };
        items[n++] = { BI_CROSS, T(K_SHOW_JSON) };
        items[n++] = { BI_CIRCLE, T(K_BACK_LIST) };
        items[n++] = { BI_L1R1, T(K_SWITCH_TAB) };
        break;
    case SCR_PKG_JSON:
        items[n++] = { BI_CIRCLE, T(K_BACK_DETAILS) };
        items[n++] = { BI_L1R1, T(K_SWITCH_TAB) };
        break;
    case SCR_CAT_MGR: {
        int na = (int)g_mgr_active.size();
        int total = na + (int)g_mgr_disabled.size();
        items[n++] = { BI_DPAD_V, T(K_MOVE) };
        if (g_mgr_sel >= 0 && g_mgr_sel < na) {
            items[n++] = { BI_CROSS, T(K_DISABLE) };
            items[n++] = { BI_TRIANGLE, T(K_HOLD_REMOVE) };
        } else if (g_mgr_sel >= na && g_mgr_sel < total) {
            items[n++] = { BI_CROSS, T(K_ACTIVATE) };
            items[n++] = { BI_TRIANGLE, T(K_HOLD_REMOVE) };
        }
        items[n++] = { BI_SQUARE, T(K_SOURCES) };
        items[n++] = { BI_L1R1, T(K_SWITCH_TAB) };
        break;
    }
    default:
        break;
    }

    const int statusMaxW = 320;
    const int statusLeft = CX + CW - statusMaxW;
    const int dividerX = statusLeft - 20;
    const int availRight = dividerX - 18;
    int sumW = 0;
    for (int i = 0; i < n; ++i) {
        if (items[i].icon == BI_NONE) {
            sumW += g_scene->MeasureText(items[i].text, g_fontBody) + 8;
        } else {
            sumW += button_icon_width(items[i].icon) + 10 +
                    g_scene->MeasureText(items[i].text, g_fontBody);
        }
    }
    int gap = 28;
    if (n > 1) {
        int room = availRight - 36;
        int maxGap = (room - sumW) / (n - 1);
        if (maxGap < gap) gap = maxGap;
        if (gap < 10) gap = 10;
    }

    int cy = UI_FOOTER_Y + 40;
    int baseline = cy + 9;
    int x = 36;
    for (int i = 0; i < n; ++i) {
        if (items[i].icon == BI_NONE) {
            g_scene->DrawText(items[i].text, g_fontBody, x + 8, baseline,
                              COL_MUTED);
            x += g_scene->MeasureText(items[i].text, g_fontBody) + 8 + gap;
        } else {
            int iw = draw_button_icon(x, cy, items[i].icon);
            int tx = x + iw + 10;
            g_scene->DrawText(items[i].text, g_fontBody, tx, baseline, COL_TEXT);
            x = tx + g_scene->MeasureText(items[i].text, g_fontBody) + gap;
        }
    }

    g_scene->DrawRectangle(dividerX, UI_FOOTER_Y + 24, 1, 32, COL_BORDER);
    if (g_screen == SCR_CAT_MGR && g_mgr_hold_active) {
        int bx = statusLeft;
        int bw = statusMaxW;
        int bh = 10;
        int by = UI_FOOTER_Y + 18;
        g_scene->DrawRoundedRect(bx, by, bw, bh, 5, COL_CARD_HI);
        int fw = (int)((float)bw * g_mgr_hold_progress);
        if (fw > 4) {
            Color fill = g_mgr_hold_progress >= 0.99f ? COL_OK : COL_ACCENT;
            g_scene->DrawRoundedRect(bx, by, fw, bh, 5, fill);
        }
    }
    std::string st = truncate_width(g_status, g_fontSmall, statusMaxW);
    draw_right(st.c_str(), g_fontSmall, CX + CW, baseline, COL_MUTED);
}

static int read_last_sync_cached(char *buf, size_t sz)
{
    int n = sscu_read_text_file(SSCU_LAST_SYNC_PATH, buf, sz);
    if (n < 0) buf[0] = 0;
    return n >= 0;
}

static void draw_content_heading(const char *title, const char *sub)
{
    (void)sub;
    std::string crumb = breadcrumb_text();
    if (!crumb.empty()) {
        g_scene->DrawText(truncate_width(crumb, g_fontH2, CW).c_str(),
                          g_fontH2, CX, 232, COL_TEXT);
    } else {
        g_scene->DrawText(truncate_width(title, g_fontTitle, CW).c_str(),
                          g_fontTitle, CX, 246, COL_TEXT);
    }
    g_scene->DrawRectangle(CX, 270, CW, 1, COL_BORDER);
}

static void draw_status_badge(int x, int y, const char *label, Color bg, int w = 0)
{
    int tw = g_scene->MeasureText(label, g_fontTiny);
    if (w <= 0) w = tw + 24;
    g_scene->DrawRectangle(x, y, w, 30, bg);
    g_scene->DrawText(label, g_fontTiny, x + (w - tw) / 2, y + 23, COL_BLACK);
}

static int count_active_catalogs(void)
{
    int n = 0;
    DIR *d = opendir("/data/SecretStash/catalogs");
    if (!d) return 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        size_t len = strlen(de->d_name);
        if (len > 5 && strcmp(de->d_name + len - 5, ".json") == 0) n++;
    }
    closedir(d);
    return n;
}

static bool g_ss_meta_scanned = false;
static bool g_ss_meta_found = false;
static char g_ss_meta_title[128] = "";
static char g_ss_meta_version[32] = "";
static char g_ss_meta_path[512] = "";

static unsigned int sfo_le16(const unsigned char *p)
{
    return (unsigned int)p[0] | ((unsigned int)p[1] << 8);
}

static unsigned int sfo_le32(const unsigned char *p)
{
    return (unsigned int)p[0] | ((unsigned int)p[1] << 8) |
           ((unsigned int)p[2] << 16) | ((unsigned int)p[3] << 24);
}

static bool str_contains_ci(const char *hay, const char *needle)
{
    if (!hay || !needle || !needle[0]) return false;
    size_t nlen = strlen(needle);
    for (const char *p = hay; *p; ++p) {
        size_t i = 0;
        while (i < nlen && p[i]) {
            char a = p[i];
            char b = needle[i];
            if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
            if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
            if (a != b) break;
            i++;
        }
        if (i == nlen) return true;
    }
    return false;
}

static void sfo_clean_string(char *s)
{
    if (!s) return;
    char *p = s;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    size_t len = strlen(s);
    while (len > 0 &&
           (s[len - 1] == ' ' || s[len - 1] == '\t' || s[len - 1] == '\r' ||
            s[len - 1] == '\n' || (unsigned char)s[len - 1] < 0x20))
        s[--len] = 0;
    for (char *q = s; *q; ++q)
        if ((unsigned char)*q < 0x20 || (unsigned char)*q == 0x7f) *q = ' ';
}

static int read_sfo_title_ver(const char *path, char *title, size_t title_sz,
                              char *appver, size_t appver_sz)
{
    if (!title || title_sz == 0 || !appver || appver_sz == 0) return 0;
    title[0] = 0;
    appver[0] = 0;
    unsigned long long fsz = 0;
    if (!sscu_file_stat(path, &fsz, NULL) || fsz < 20 || fsz > 256ull * 1024ull)
        return 0;
    unsigned char *buf = (unsigned char *)malloc((size_t)fsz);
    if (!buf) return 0;
    FILE *f = fopen(path, "rb");
    size_t n = 0;
    if (f) {
        n = fread(buf, 1, (size_t)fsz, f);
        fclose(f);
    }
    if (n < 20) {
        free(buf);
        return 0;
    }
    unsigned int magic = sfo_le32(buf);
    if (magic != 0x46535000u && magic != 0x00505346u) {
        free(buf);
        return 0;
    }
    unsigned int key_off = sfo_le32(buf + 8);
    unsigned int data_off = sfo_le32(buf + 12);
    unsigned int count = sfo_le32(buf + 16);
    if (key_off >= n || data_off >= n || count == 0 || count > 512) {
        free(buf);
        return 0;
    }
    for (unsigned int i = 0; i < count; ++i) {
        size_t ent = 20 + (size_t)i * 16;
        if (ent + 16 > n) break;
        unsigned int key_rel = sfo_le16(buf + ent);
        unsigned int fmt = sfo_le16(buf + ent + 2);
        unsigned int dlen = sfo_le32(buf + ent + 4);
        unsigned int data_rel = sfo_le32(buf + ent + 8);
        if (fmt == 0x0404u) continue;
        size_t kabs = (size_t)key_off + key_rel;
        if (kabs >= n) continue;
        const char *key = (const char *)(buf + kabs);
        size_t kmax = n - kabs;
        size_t klen = 0;
        while (klen < kmax && key[klen] != 0) klen++;
        if (klen == 0 || klen >= 64) continue;
        char keybuf[64];
        memcpy(keybuf, key, klen);
        keybuf[klen] = 0;
        char *dst = NULL;
        size_t dstsz = 0;
        if (strcmp(keybuf, "TITLE") == 0) {
            dst = title;
            dstsz = title_sz;
        } else if (strcmp(keybuf, "APP_VER") == 0) {
            dst = appver;
            dstsz = appver_sz;
        } else {
            continue;
        }
        if (dlen == 0 || data_rel > n - (size_t)data_off) continue;
        size_t dabs = (size_t)data_off + data_rel;
        size_t avail = n - dabs;
        if (avail == 0) continue;
        size_t copy = dlen;
        if (copy > avail) copy = avail;
        if (copy >= dstsz) copy = dstsz - 1;
        memcpy(dst, buf + dabs, copy);
        dst[copy] = 0;
        sfo_clean_string(dst);
    }
    free(buf);
    return title[0] || appver[0];
}

static void detect_secret_stash_meta(void)
{
    if (g_ss_meta_scanned) return;
    g_ss_meta_scanned = true;
    static const char *SCAN_DIRS[2] = {
        "/system_data/priv/appmeta",
        "/user/appmeta",
    };
    int opened_any = 0;
    int sfo_total = 0;
    int sfo_readable = 0;
    for (int di = 0; di < 2; ++di) {
        DIR *d = opendir(SCAN_DIRS[di]);
        if (!d) {
            sscu_log("INFO", "secret stash appmeta dir=%s result=unavailable",
                     SCAN_DIRS[di]);
            continue;
        }
        opened_any++;
        struct dirent *de;
        while ((de = readdir(d)) != NULL) {
            if (de->d_name[0] == '.' || de->d_name[0] == 0) continue;
            char path[512];
            snprintf(path, sizeof(path), "%s/%s/param.sfo", SCAN_DIRS[di],
                     de->d_name);
            char title[128] = "";
            char appver[32] = "";
            sfo_total++;
            if (!read_sfo_title_ver(path, title, sizeof(title), appver,
                                    sizeof(appver)))
                continue;
            sfo_readable++;
            if (!str_contains_ci(title, "Secret Stash")) continue;
            if (!g_ss_meta_found) {
                g_ss_meta_found = true;
                snprintf(g_ss_meta_title, sizeof(g_ss_meta_title), "%s", title);
                snprintf(g_ss_meta_path, sizeof(g_ss_meta_path), "%s", path);
            }
            if (appver[0]) {
                snprintf(g_ss_meta_version, sizeof(g_ss_meta_version), "%s",
                         appver);
                snprintf(g_ss_meta_path, sizeof(g_ss_meta_path), "%s", path);
                closedir(d);
                sscu_log("INFO",
                         "secret stash appmeta found path=%s title=%s version=%s",
                         path, title, appver);
                return;
            }
        }
        closedir(d);
    }
    if (!g_ss_meta_found) {
        static const char *DIRECT_SFO[2] = {
            "/system_data/priv/appmeta/SSTH00001/param.sfo",
            "/user/appmeta/SSTH00001/param.sfo",
        };
        for (int i = 0; i < 2; ++i) {
            char title[128] = "";
            char appver[32] = "";
            int rr = read_sfo_title_ver(DIRECT_SFO[i], title, sizeof(title),
                                        appver, sizeof(appver));
            if (rr) {
                sscu_log("INFO",
                         "secret stash direct sfo path=%s title=%s version=%s",
                         DIRECT_SFO[i], title,
                         appver[0] ? appver : "unknown");
                if (str_contains_ci(title, "Secret Stash")) {
                    g_ss_meta_found = true;
                    snprintf(g_ss_meta_title, sizeof(g_ss_meta_title), "%s",
                             title);
                    snprintf(g_ss_meta_path, sizeof(g_ss_meta_path), "%s",
                             DIRECT_SFO[i]);
                    if (appver[0]) {
                        snprintf(g_ss_meta_version, sizeof(g_ss_meta_version),
                                 "%s", appver);
                        return;
                    }
                }
            } else {
                sscu_log("INFO", "secret stash direct sfo path=%s result=fail",
                         DIRECT_SFO[i]);
            }
        }
    }
    if (g_ss_meta_found)
        sscu_log("INFO",
                 "secret stash appmeta found path=%s title=%s version=unknown",
                 g_ss_meta_path, g_ss_meta_title);
    else if (!opened_any)
        sscu_log("WARN",
                 "secret stash appmeta not found reason=dirs_unavailable");
    else if (sfo_readable == 0)
        sscu_log("WARN",
                 "secret stash appmeta not found reason=no_readable_sfo entries=%d",
                 sfo_total);
    else
        sscu_log("INFO",
                 "secret stash appmeta not found reason=no_title_match readable=%d",
                 sfo_readable);
}

static void draw_dashboard(void)
{
    draw_content_heading(T(K_NAV_UPDATE), NULL);

    detect_secret_stash_meta();
    int active = count_active_catalogs();
    unsigned long long reg_sz = 0;
    int ss_ready = sscu_file_stat("/data/SecretStash/registry.json", &reg_sz, NULL) &&
                   reg_sz > 0;
    int y = CT + 8;
    if (ss_ready) {
        char primary[160];
        if (g_ss_meta_version[0])
            snprintf(primary, sizeof(primary), T(K_SS_VER_FMT),
                     g_ss_meta_version);
        else
            snprintf(primary, sizeof(primary), "%s", T(K_SS_FOUND));
        g_scene->DrawText(truncate_width(primary, g_fontH2, CW - 16).c_str(),
                          g_fontH2, CX + 8, y + 34, COL_OK);
        char secondary[200];
        snprintf(secondary, sizeof(secondary), T(K_SS_PATH_FMT),
                 "/data/SecretStash");
        if (!g_ss_meta_version[0]) {
            size_t sl = strlen(secondary);
            snprintf(secondary + sl, sizeof(secondary) - sl,
                     "  \xE2\x80\xA2  SSTH00001");
        }
        g_scene->DrawText(truncate_width(secondary, g_fontSmall, CW - 16).c_str(),
                          g_fontSmall, CX + 8, y + 74, COL_MUTED);
        y += 52 + 42;
    } else {
        g_scene->DrawText(T(K_SS_NOT_FOUND), g_fontH2, CX + 8, y + 34,
                          COL_WARN);
        y += 52;
        g_scene->DrawText(truncate_width(T(K_SS_HINT), g_fontSmall, CW - 16).c_str(),
                          g_fontSmall, CX + 8, y + 22, COL_MUTED);
        y += 42;
    }

    char lsync[4096];
    int has_sync = read_last_sync_cached(lsync, sizeof(lsync)) && lsync[0];
    if (active == 0 || !has_sync) {
        y += 40;
        draw_button_icon(CX + 8, y - 9, BI_CROSS);
        g_scene->DrawText(T(K_FIRST_STEP1), g_fontBody, CX + 52, y, COL_TEXT);
        y += 54;
        g_scene->DrawText(T(K_FIRST_STEP2), g_fontBody, CX + 52, y, COL_TEXT2);
        return;
    }

    char catbuf[160];
    snprintf(catbuf, sizeof(catbuf), T(K_CAT_ACTIVE), active);
    g_scene->DrawText(catbuf, g_fontBody, CX + 8, y + 34, COL_TEXT);
    y += 66;

    long long mt = 0;
    std::string ts_s = get_kv(lsync, "timestamp");
    if (!ts_s.empty()) mt = atoll(ts_s.c_str());
    if (mt <= 0) {
        unsigned long long sz = 0;
        if (sscu_file_stat(SSCU_LAST_SYNC_PATH, &sz, &mt)) {
            /* fallback to file mtime for older last_sync.txt */
        } else {
            mt = 0;
        }
    }
    char tbuf[48];
    format_time(mt, tbuf, sizeof(tbuf));
    std::string fail_s = get_kv(lsync, "fail");
    std::string cfail_s = get_kv(lsync, "checks_fail");
    bool warn = (!fail_s.empty() && atoi(fail_s.c_str()) > 0) ||
                (!cfail_s.empty() && atoi(cfail_s.c_str()) > 0);
    char lline[320];
    snprintf(lline, sizeof(lline), T(warn ? K_LAST_WARN : K_LAST_OK), tbuf);
    g_scene->DrawText(truncate_width(lline, g_fontBody, CW - 16).c_str(),
                      g_fontBody, CX + 8, y + 20, warn ? COL_WARN : COL_TEXT2);
    y += 78;

    int ry = y + 16;
    int rh = 126;
    draw_panel(CX, ry, CW, rh, COL_CARD);
    g_scene->DrawRectangle(CX + 1, ry + 1, 4, rh - 2, COL_ACCENT);
    g_scene->DrawText(T(K_UPDATE_CATALOGS), g_fontNav, CX + 34, ry + 52, COL_TEXT);
    g_scene->DrawText(truncate_width(T(K_UPDATE_SUB), g_fontSmall, CW - 140).c_str(),
                      g_fontSmall, CX + 34, ry + 92, COL_TEXT2);
    g_scene->DrawText("\xE2\x96\xB6", g_fontNav, CX + CW - 48, ry + 72, COL_ACCENT);
}

/* ------------------------- Packages -------------------------------- */

static void open_packages_root(void)
{
    packages_scan(g_pkg_idx);
    g_pkg_loaded = true;
    g_pkg_cat_sel = 0;
    g_screen = SCR_PKG_CATALOGS;
    char st[160];
    if (!g_pkg_idx.catalogs.empty())
        snprintf(st, sizeof(st), T(K_FMT_PACKAGES), (int)g_pkg_idx.packages.size());
    else if (g_pkg_idx.errors > 0)
        snprintf(st, sizeof(st), T(K_PKG_PARSE_ERR), g_pkg_idx.error_file);
    else
        snprintf(st, sizeof(st), "%s", T(K_NO_CATALOGS));
    set_status(st);
    g_dirty = true;
}

static void packages_rescan(void)
{
    packages_scan(g_pkg_idx);
    g_pkg_loaded = true;
    char st[160];
    if (!g_pkg_idx.catalogs.empty())
        snprintf(st, sizeof(st), T(K_FMT_PACKAGES), (int)g_pkg_idx.packages.size());
    else if (g_pkg_idx.errors > 0)
        snprintf(st, sizeof(st), T(K_PKG_PARSE_ERR), g_pkg_idx.error_file);
    else
        snprintf(st, sizeof(st), "%s", T(K_NO_CATALOGS));
    set_status(st);
    g_dirty = true;
}

static bool mgr_json_name(const char *name)
{
    if (!name || !name[0]) return false;
    size_t len = strlen(name);
    return len > 5 && strcmp(name + len - 5, ".json") == 0;
}

static bool mgr_path_exists(const std::string &path)
{
    struct stat st;
    return stat(path.c_str(), &st) == 0;
}

static std::vector<std::string> mgr_list_dir(const char *dir)
{
    std::vector<std::string> names;
    DIR *d = opendir(dir);
    if (!d) return names;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (mgr_json_name(de->d_name)) names.push_back(de->d_name);
    }
    closedir(d);
    std::sort(names.begin(), names.end());
    return names;
}

static std::string mgr_unique_name(const char *dir, const std::string &name,
                                   bool restore)
{
    std::string stem = name;
    std::string ext;
    if (name.size() > 5) {
        stem = name.substr(0, name.size() - 5);
        ext = name.substr(name.size() - 5);
    }
    std::string candidate = name;
    if (!mgr_path_exists(std::string(dir) + "/" + candidate)) return candidate;
    if (restore) {
        candidate = stem + "-restored" + ext;
        if (!mgr_path_exists(std::string(dir) + "/" + candidate))
            return candidate;
        for (int n = 2; n < 1000; ++n) {
            char num[24];
            snprintf(num, sizeof(num), "-%d", n);
            candidate = stem + "-restored" + num + ext;
            if (!mgr_path_exists(std::string(dir) + "/" + candidate))
                return candidate;
        }
    } else {
        for (int n = 2; n < 1000; ++n) {
            char num[24];
            snprintf(num, sizeof(num), "-%d", n);
            candidate = stem + num + ext;
            if (!mgr_path_exists(std::string(dir) + "/" + candidate))
                return candidate;
        }
    }
    return name;
}

static bool mgr_move_file(const char *src_dir, const char *dst_dir,
                          const std::string &name, bool restore,
                          std::string &new_name)
{
    new_name = mgr_unique_name(dst_dir, name, restore);
    std::string src = std::string(src_dir) + "/" + name;
    std::string dst = std::string(dst_dir) + "/" + new_name;
    return rename(src.c_str(), dst.c_str()) == 0;
}

static void cat_mgr_clamp(void)
{
    int na = (int)g_mgr_active.size();
    int nd = (int)g_mgr_disabled.size();
    int total = na + nd;
    if (total <= 0) {
        g_mgr_sel = 0;
        g_mgr_scroll_a = 0;
        g_mgr_scroll_d = 0;
        return;
    }
    if (g_mgr_sel < 0) g_mgr_sel = 0;
    if (g_mgr_sel >= total) g_mgr_sel = total - 1;
    if (g_mgr_sel < na) {
        if (g_mgr_sel < g_mgr_scroll_a) g_mgr_scroll_a = g_mgr_sel;
        if (g_mgr_sel >= g_mgr_scroll_a + MGR_ACTIVE_VISIBLE)
            g_mgr_scroll_a = g_mgr_sel - MGR_ACTIVE_VISIBLE + 1;
        int max_a = na > MGR_ACTIVE_VISIBLE ? na - MGR_ACTIVE_VISIBLE : 0;
        if (g_mgr_scroll_a > max_a) g_mgr_scroll_a = max_a;
        if (g_mgr_scroll_a < 0) g_mgr_scroll_a = 0;
    } else {
        int di = g_mgr_sel - na;
        if (di < g_mgr_scroll_d) g_mgr_scroll_d = di;
        if (di >= g_mgr_scroll_d + MGR_DISABLED_VISIBLE)
            g_mgr_scroll_d = di - MGR_DISABLED_VISIBLE + 1;
        int max_d = nd > MGR_DISABLED_VISIBLE ? nd - MGR_DISABLED_VISIBLE : 0;
        if (g_mgr_scroll_d > max_d) g_mgr_scroll_d = max_d;
        if (g_mgr_scroll_d < 0) g_mgr_scroll_d = 0;
    }
}

static void cat_mgr_hold_reset(void)
{
    g_mgr_hold_active = false;
    g_mgr_hold_idx = -1;
    g_mgr_hold_start_ms = 0;
    g_mgr_hold_progress = 0.0f;
}

static void load_catalog_times_ui(void)
{
    g_catalog_times.clear();
    static char buf[32768];
    int n = sscu_read_text_file(SSCU_CATALOG_TIMES_PATH, buf, sizeof(buf));
    if (n <= 0) return;
    char *p = buf;
    while (*p) {
        char *eol = strchr(p, '\n');
        size_t len = eol ? (size_t)(eol - p) : strlen(p);
        while (len > 0 && p[len - 1] == '\r') len--;
        if (len > 0) {
            std::string line(p, len);
            size_t eq = line.rfind('=');
            if (eq != std::string::npos && eq > 0 && eq + 1 < line.size()) {
                std::string name = line.substr(0, eq);
                std::string tss = line.substr(eq + 1);
                char *endp = NULL;
                long long ts = strtoll(tss.c_str(), &endp, 10);
                if (endp && *endp == 0 && ts > 0)
                    g_catalog_times[name] = ts;
            }
        }
        if (!eol) break;
        p = eol + 1;
    }
}

static long long catalog_time_for(const std::string &name)
{
    std::map<std::string, long long>::const_iterator it =
        g_catalog_times.find(name);
    return it == g_catalog_times.end() ? 0 : it->second;
}

static void reload_cat_mgr(void)
{
    cat_mgr_hold_reset();
    load_catalog_times_ui();
    sscu_ensure_dirs();
    packages_scan(g_pkg_idx);
    g_pkg_loaded = true;
    if (g_pkg_filter >= (int)g_pkg_idx.catalogs.size()) g_pkg_filter = -1;

    g_mgr_active.clear();
    g_mgr_disabled.clear();

    std::vector<std::string> active = mgr_list_dir("/data/SecretStash/catalogs");
    for (size_t i = 0; i < active.size(); ++i) {
        CatMgrItem item;
        item.name = active[i];
        char path[512];
        snprintf(path, sizeof(path), "/data/SecretStash/catalogs/%s",
                 item.name.c_str());
        unsigned long long sz = 0;
        if (sscu_file_stat(path, &sz, NULL)) item.size = sz;
        item.packages = -1;
        for (size_t ci = 0; ci < g_pkg_idx.catalogs.size(); ++ci) {
            if (g_pkg_idx.catalogs[ci].filename == item.name) {
                item.packages = g_pkg_idx.catalogs[ci].packages;
                break;
            }
        }
        g_mgr_active.push_back(item);
    }

    std::vector<std::string> disabled =
        mgr_list_dir(SSCU_UPDATER_DIR "/disabled");
    for (size_t i = 0; i < disabled.size(); ++i) {
        CatMgrItem item;
        item.name = disabled[i];
        char path[512];
        snprintf(path, sizeof(path), SSCU_UPDATER_DIR "/disabled/%s",
                 item.name.c_str());
        unsigned long long sz = 0;
        if (sscu_file_stat(path, &sz, NULL)) item.size = sz;
        g_mgr_disabled.push_back(item);
    }
    cat_mgr_clamp();
}

static void open_catalogs(void)
{
    g_screen = SCR_CAT_MGR;
    g_mgr_sel = 0;
    g_mgr_scroll_a = 0;
    g_mgr_scroll_d = 0;
    reload_cat_mgr();
    set_status(T(K_CATALOGS_WORD));
    g_dirty = true;
}

static void cat_mgr_after_change(void)
{
    remove("/data/SecretStash/catalog-counts");
    reload_cat_mgr();
    int rows = 1 + (int)g_pkg_idx.catalogs.size();
    if (g_pkg_cat_sel >= rows) g_pkg_cat_sel = rows - 1;
    if (g_pkg_cat_sel < 0) g_pkg_cat_sel = 0;
}

static void cat_mgr_disable_selected(void)
{
    int na = (int)g_mgr_active.size();
    if (g_mgr_sel < 0 || g_mgr_sel >= na) return;
    std::string name = g_mgr_active[g_mgr_sel].name;
    std::string new_name;
    mkdir(SSCU_UPDATER_DIR "/disabled", 0777);
    bool ok = mgr_move_file("/data/SecretStash/catalogs",
                            SSCU_UPDATER_DIR "/disabled", name, false,
                            new_name);
    if (ok) {
        sscu_log("INFO", "catalog mgr disable name=%s -> disabled/%s",
                 name.c_str(), new_name.c_str());
    } else {
        sscu_log("WARN", "catalog mgr disable failed name=%s", name.c_str());
    }
    cat_mgr_after_change();
    set_status(T(ok ? K_DISABLED_DONE : K_FAILED_L));
    g_dirty = true;
}

static void cat_mgr_activate_selected(void)
{
    int na = (int)g_mgr_active.size();
    int di = g_mgr_sel - na;
    if (di < 0 || di >= (int)g_mgr_disabled.size()) return;
    std::string name = g_mgr_disabled[di].name;
    std::string new_name;
    bool ok = mgr_move_file(SSCU_UPDATER_DIR "/disabled",
                            "/data/SecretStash/catalogs", name, true,
                            new_name);
    if (ok) {
        sscu_log("INFO", "catalog mgr activate name=%s -> catalogs/%s",
                 name.c_str(), new_name.c_str());
    } else {
        sscu_log("WARN", "catalog mgr activate failed name=%s", name.c_str());
    }
    cat_mgr_after_change();
    set_status(T(ok ? K_ACTIVATED_DONE : K_FAILED_L));
    g_dirty = true;
}

static void cat_mgr_remove_selected(void)
{
    int na = (int)g_mgr_active.size();
    bool ok = false;
    if (g_mgr_sel >= 0 && g_mgr_sel < na) {
        std::string name = g_mgr_active[g_mgr_sel].name;
        char path[512];
        snprintf(path, sizeof(path), "/data/SecretStash/catalogs/%s",
                 name.c_str());
        ok = (remove(path) == 0);
        if (ok)
            sscu_log("INFO", "catalog mgr remove name=%s removed=1",
                     name.c_str());
        else
            sscu_log("WARN", "catalog mgr remove failed name=%s", name.c_str());
    } else if (g_mgr_sel >= na) {
        int di = g_mgr_sel - na;
        if (di >= (int)g_mgr_disabled.size()) return;
        std::string name = g_mgr_disabled[di].name;
        char path[512];
        snprintf(path, sizeof(path), SSCU_UPDATER_DIR "/disabled/%s",
                 name.c_str());
        ok = (remove(path) == 0);
        if (ok)
            sscu_log("INFO", "catalog mgr remove disabled name=%s removed=1",
                     name.c_str());
        else
            sscu_log("WARN", "catalog mgr remove disabled failed name=%s",
                     name.c_str());
    } else {
        return;
    }
    cat_mgr_after_change();
    set_status(T(ok ? K_REMOVED : K_FAILED_L));
    g_dirty = true;
}

static void rebuild_pkg_visible(void)
{
    g_pkg_visible.clear();
    if (g_pkg_filter < 0) {
        for (int i = 0; i < (int)g_pkg_idx.packages.size(); ++i)
            g_pkg_visible.push_back(i);
    } else if (g_pkg_filter < (int)g_pkg_idx.catalogs.size()) {
        const std::string &file = g_pkg_idx.catalogs[g_pkg_filter].filename;
        for (int i = 0; i < (int)g_pkg_idx.packages.size(); ++i)
            if (g_pkg_idx.packages[i].catalog == file)
                g_pkg_visible.push_back(i);
    }
    g_pkg_sel = 0;
    g_pkg_scroll = 0;
}

static void open_package_list(int filter)
{
    g_pkg_filter = filter;
    rebuild_pkg_visible();
    g_screen = SCR_PKG_LIST;
    char st[120];
    snprintf(st, sizeof(st), T(K_FMT_PACKAGES), (int)g_pkg_visible.size());
    set_status(st);
    g_dirty = true;
}

static void build_detail_lines(const PackageEntry *e)
{
    g_detail_lines.clear();
    int maxW = 1236;
    auto add_wrapped = [&](const std::string &text, Color c) {
        std::vector<std::string> lines = wrap_lines(text, g_fontSmall, maxW);
        for (size_t i = 0; i < lines.size(); ++i)
            g_detail_lines.push_back({ lines[i], c });
    };
    g_detail_lines.push_back({ std::string(T(K_TITLE_L)) + ":", COL_ACCENT2 });
    add_wrapped(e->name, COL_TEXT);
    g_detail_lines.push_back({ "", COL_TEXT });
    g_detail_lines.push_back({ std::string(T(K_TID_L)) + ": " + e->title_id, COL_TEXT2 });
    char line[300];
    std::string reg = e->region.empty() ? "-" : e->region;
    std::string typ = e->type.empty() ? T(K_UNKNOWN) : e->type;
    snprintf(line, sizeof(line), "%s: %s   %s: %s", T(K_TYPE_L),
             e->type.empty() ? kind_label(e->kind) : typ.c_str(),
             T(K_REGION_L), reg.c_str());
    g_detail_lines.push_back({ line, COL_TEXT2 });
    std::string ver = e->version.empty() ? "-" : e->version;
    char sz[48];
    format_size(e->size, sz, sizeof(sz));
    snprintf(line, sizeof(line), "%s: %s   %s: %s", T(K_VERSION), ver.c_str(),
             T(K_SIZE_L), sz);
    g_detail_lines.push_back({ line, COL_TEXT2 });
    snprintf(line, sizeof(line), "%s: %s   %s: %s", T(K_MINFW_L),
             e->min_fw.empty() ? "-" : e->min_fw.c_str(), T(K_CATALOG_L),
             e->catalog.c_str());
    g_detail_lines.push_back({ line, COL_TEXT2 });
    g_detail_lines.push_back({ "", COL_TEXT });
    g_detail_lines.push_back({ std::string(T(K_SOURCES_L)) + ":", COL_ACCENT2 });
    int shownSources = 0, shownUrls = 0;
    const int maxUrls = 8;
    for (size_t i = 0; i < e->sources.size(); ++i) {
        const PkgSource &s = e->sources[i];
        std::string host = packages_host_display(s.url);
        std::string access = s.access.empty() ? "source" : s.access;
        if (shownUrls >= maxUrls) break;
        add_wrapped(host + " \xE2\x80\xA2 " + access, COL_TEXT);
        add_wrapped(s.url, COL_TEXT2);
        shownSources++;
        shownUrls++;
    }
    if (e->sources.empty()) add_wrapped(T(K_NO_SOURCES), COL_MUTED);
    if (shownUrls < (int)e->sources.size() && shownUrls == maxUrls) {
        snprintf(line, sizeof(line), T(K_MORE_SOURCES),
                 (int)e->sources.size() - shownUrls);
        g_detail_lines.push_back({ line, COL_MUTED });
    }
    g_detail_scroll = 0;
}

static void open_package_detail(int pkgIndex)
{
    if (pkgIndex < 0 || pkgIndex >= (int)g_pkg_idx.packages.size()) return;
    g_detail_pkg = pkgIndex;
    build_detail_lines(&g_pkg_idx.packages[pkgIndex]);
    g_screen = SCR_PKG_DETAIL;
    g_status[0] = 0;
    g_dirty = true;
}

static void draw_scrollbar(int x, int y, int h, int total, int visible, int scroll)
{
    g_scene->DrawRectangle(x, y, 10, h, COL_CARD_HI);
    if (total <= visible || total <= 0) {
        g_scene->DrawRectangle(x, y, 10, h, COL_ACCENT2);
        return;
    }
    int thumbH = (h * visible) / total;
    if (thumbH < 36) thumbH = 36;
    int maxScroll = total - visible;
    int ty = y + ((h - thumbH) * scroll) / (maxScroll > 0 ? maxScroll : 1);
    g_scene->DrawRectangle(x, ty, 10, thumbH, COL_ACCENT2);
}

static void draw_cat_mgr(void)
{
    draw_content_heading(T(K_CATALOGS_WORD), NULL);
    draw_panel(CX, CT, CW, CH, COL_CARD);

    int na = (int)g_mgr_active.size();
    int nd = (int)g_mgr_disabled.size();
    const int tx = CX + 44;
    const int rowH = 58;
    const int activeY0 = CT + 72;
    const int activeHeadY = CT + 48;
    const int sepY = CT + 378;
    const int disabledHeadY = CT + 420;
    const int disabledY0 = CT + 444;

    /* Active section */
    g_scene->DrawText(T(K_ACTIVE), g_fontH2, CX + 32, activeHeadY, COL_ACCENT2);
    g_scene->DrawRectangle(CX + 32, CT + 60, CW - 64, 1, COL_BORDER);
    if (na == 0) {
        g_scene->DrawText(truncate_width(T(K_NO_CATALOGS), g_fontBody, CW - 100).c_str(),
                          g_fontBody, tx, activeY0 + 44, COL_TEXT2);
    } else {
        for (int r = 0; r < MGR_ACTIVE_VISIBLE; ++r) {
            int idx = g_mgr_scroll_a + r;
            if (idx >= na) break;
            const CatMgrItem &item = g_mgr_active[idx];
            int y = activeY0 + r * rowH;
            bool sel = (idx == g_mgr_sel);
            if (sel) {
                g_scene->DrawRectangle(CX + 16, y, CW - 32, rowH - 6, COL_SEL);
                g_scene->DrawRectangle(CX + 16, y, 4, rowH - 6, COL_ACCENT);
            } else {
                g_scene->DrawRectangle(CX + 16, y + rowH - 7, CW - 32, 1, COL_BORDER);
            }
            std::string shownName =
                truncate_width(item.name, g_fontBody, CW - 150);
            g_scene->DrawText(shownName.c_str(), g_fontBody, tx, y + 25,
                              COL_TEXT);
            char sz[48];
            format_size(item.size, sz, sizeof(sz));
            long long ct = catalog_time_for(item.name);
            char tbuf[48] = "";
            if (ct > 0) format_time(ct, tbuf, sizeof(tbuf));
            char sub[240];
            if (item.packages >= 0) {
                if (ct > 0)
                    snprintf(sub, sizeof(sub), "%s  \xE2\x80\xA2  %d %s  \xE2\x80\xA2  %s: %s",
                             sz, item.packages, T(K_PKGS_WORD),
                             T(K_CAT_UPDATED), tbuf);
                else
                    snprintf(sub, sizeof(sub), "%s  \xE2\x80\xA2  %d %s", sz,
                             item.packages, T(K_PKGS_WORD));
            } else {
                if (ct > 0)
                    snprintf(sub, sizeof(sub), "%s  \xE2\x80\xA2  -  \xE2\x80\xA2  %s: %s",
                             sz, T(K_CAT_UPDATED), tbuf);
                else
                    snprintf(sub, sizeof(sub), "%s  \xE2\x80\xA2  -", sz);
            }
            g_scene->DrawText(truncate_width(sub, g_fontSmall, CW - 150).c_str(),
                              g_fontSmall, tx, y + 47, COL_TEXT2);
        }
        if (na > MGR_ACTIVE_VISIBLE)
            draw_scrollbar(CX + CW - 24, activeY0, MGR_ACTIVE_VISIBLE * rowH - 8,
                           na, MGR_ACTIVE_VISIBLE, g_mgr_scroll_a);
    }

    g_scene->DrawRectangle(CX + 32, sepY, CW - 64, 1, COL_BORDER);

    /* Disabled section */
    g_scene->DrawText(T(K_DISABLED_SECTION), g_fontH2, CX + 32, disabledHeadY,
                      COL_ACCENT2);
    g_scene->DrawRectangle(CX + 32, CT + 432, CW - 64, 1, COL_BORDER);
    if (nd == 0) {
        g_scene->DrawText(T(K_NO_DISABLED), g_fontBody, tx, disabledY0 + 44,
                          COL_TEXT2);
    } else {
        for (int r = 0; r < MGR_DISABLED_VISIBLE; ++r) {
            int idx = g_mgr_scroll_d + r;
            if (idx >= nd) break;
            const CatMgrItem &item = g_mgr_disabled[idx];
            int y = disabledY0 + r * rowH;
            bool sel = (g_mgr_sel == na + idx);
            if (sel) {
                g_scene->DrawRectangle(CX + 16, y, CW - 32, rowH - 6, COL_SEL);
                g_scene->DrawRectangle(CX + 16, y, 4, rowH - 6, COL_ACCENT);
            } else {
                g_scene->DrawRectangle(CX + 16, y + rowH - 7, CW - 32, 1, COL_BORDER);
            }
            std::string shownName =
                truncate_width(item.name, g_fontBody, CW - 150);
            g_scene->DrawText(shownName.c_str(), g_fontBody, tx, y + 25, COL_TEXT);
            char sz[48];
            format_size(item.size, sz, sizeof(sz));
            long long ct = catalog_time_for(item.name);
            char sub[240];
            if (ct > 0) {
                char tbuf[48];
                format_time(ct, tbuf, sizeof(tbuf));
                snprintf(sub, sizeof(sub), "%s  \xE2\x80\xA2  %s: %s", sz,
                         T(K_CAT_UPDATED), tbuf);
            } else {
                snprintf(sub, sizeof(sub), "%s", sz);
            }
            g_scene->DrawText(truncate_width(sub, g_fontSmall, CW - 150).c_str(),
                              g_fontSmall, tx, y + 47, COL_TEXT2);
        }
        if (nd > MGR_DISABLED_VISIBLE)
            draw_scrollbar(CX + CW - 24, disabledY0,
                           MGR_DISABLED_VISIBLE * rowH - 8, nd,
                           MGR_DISABLED_VISIBLE, g_mgr_scroll_d);
    }
}

static void draw_pkg_catalogs(void)
{
    draw_content_heading(T(K_PACKAGES), NULL);
    draw_panel(CX, CT, CW, CH, COL_CARD);

    int catN = (int)g_pkg_idx.catalogs.size();
    int rows = catN + 1;
    int visible = 7;
    if (g_pkg_cat_sel < 0) g_pkg_cat_sel = 0;
    if (g_pkg_cat_sel >= rows) g_pkg_cat_sel = rows - 1;
    int start = 0;
    if (g_pkg_cat_sel >= visible) start = g_pkg_cat_sel - visible + 1;
    int rowH = 82;
    int y = CT + 22;
    for (int r = 0; r < visible && start + r < rows; ++r) {
        int idx = start + r;
        bool sel = (idx == g_pkg_cat_sel);
        if (sel) {
            g_scene->DrawRectangle(CX + 16, y, CW - 32, rowH - 8, COL_SEL);
            g_scene->DrawRectangle(CX + 16, y, 4, rowH - 8, COL_ACCENT);
        } else {
            g_scene->DrawRectangle(CX + 16, y + rowH - 9, CW - 32, 1, COL_BORDER);
        }
        int tx = CX + 44;
        Color c1 = COL_TEXT;
        Color c2 = COL_TEXT2;
        if (idx == 0) {
            char line[200];
            snprintf(line, sizeof(line), "%s  \xE2\x80\xA2  %d %s", T(K_ALL_CATALOGS),
                     (int)g_pkg_idx.packages.size(), T(K_PKGS_WORD));
            g_scene->DrawText(truncate_width(line, g_fontBody, CW - 140).c_str(),
                              g_fontBody, tx, y + 46, c1);
        } else {
            const CatalogInfo &ci = g_pkg_idx.catalogs[idx - 1];
            char sz[48];
            format_size(ci.file_size, sz, sizeof(sz));
            char line2[220];
            snprintf(line2, sizeof(line2), "%d %s  \xE2\x80\xA2  %d %s  \xE2\x80\xA2  %s",
                     ci.packages, T(K_PKGS_WORD), ci.titles, T(K_TITLES_WORD), sz);
            std::string shownName =
                truncate_width(ci.filename, g_fontBody, CW - 140);
            g_scene->DrawText(shownName.c_str(), g_fontBody, tx, y + 34, c1);
            g_scene->DrawText(truncate_width(line2, g_fontSmall, CW - 140).c_str(),
                              g_fontSmall, tx, y + 62, c2);
        }
        y += rowH;
    }
    if (rows > visible)
        draw_scrollbar(CX + CW - 22, CT + 24, CH - 48, rows, visible, start);
    if (catN == 0 && g_pkg_idx.errors > 0 && g_pkg_idx.error_file[0]) {
        char err[300];
        snprintf(err, sizeof(err), T(K_PKG_PARSE_ERR), g_pkg_idx.error_file);
        g_scene->DrawText(truncate_width(err, g_fontSmall, CW - 80).c_str(),
                          g_fontSmall, CX + 44, CT + CH - 24, COL_FAIL);
    }
}

static void draw_pkg_list(void)
{
    std::string title = (g_pkg_filter >= 0 &&
                         g_pkg_filter < (int)g_pkg_idx.catalogs.size())
                            ? g_pkg_idx.catalogs[g_pkg_filter].filename
                            : std::string(T(K_ALL_CATALOGS));
    int total = (int)g_pkg_visible.size();
    int first = g_pkg_scroll + 1;
    int last = g_pkg_scroll + PKG_VISIBLE;
    if (last > total) last = total;
    char sub[300];
    if (total > 0)
        snprintf(sub, sizeof(sub), "%s %d-%d %s %d", T(K_ITEM), first, last,
                 T(K_OF), total);
    else
        sub[0] = 0;
    draw_content_heading(title.c_str(), total > 0 ? sub : NULL);
    draw_panel(CX, CT, CW, CH, COL_CARD);

    if (total == 0) {
        const char *msg = g_pkg_idx.catalogs.empty() ? T(K_NO_CATALOGS) : T(K_NO_PKGS_CAT);
        g_scene->DrawText(msg, g_fontBody, CX + 36, CT + 80, COL_TEXT2);
        return;
    }
    int rowH = 66;
    int y = CT + 12;
    for (int r = 0; r < PKG_VISIBLE; ++r) {
        int vi = g_pkg_scroll + r;
        if (vi >= total) break;
        const PackageEntry &e = g_pkg_idx.packages[g_pkg_visible[vi]];
        bool sel = (vi == g_pkg_sel);
        if (sel) {
            g_scene->DrawRectangle(CX + 16, y, CW - 32, rowH - 6, COL_SEL);
            g_scene->DrawRectangle(CX + 16, y, 4, rowH - 6, COL_ACCENT);
        } else {
            g_scene->DrawRectangle(CX + 16, y + rowH - 7, CW - 32, 1, COL_BORDER);
        }
        int tx = CX + 44;
        g_scene->DrawText(truncate_width(e.name, g_fontBody, CW - 130).c_str(),
                          g_fontBody, tx, y + 29, COL_TEXT);
        std::string host = e.sources.empty() ? "-" : packages_host_display(e.sources[0].url);
        char sz[48], line[420];
        format_size(e.size, sz, sizeof(sz));
        snprintf(line, sizeof(line), "%s  \xE2\x80\xA2  %s %s  \xE2\x80\xA2  %s  \xE2\x80\xA2  %s",
                 e.title_id.c_str(), T(K_VERSION),
                 e.version.empty() ? "-" : e.version.c_str(), sz, host.c_str());
        g_scene->DrawText(truncate_width(line, g_fontSmall, CW - 130).c_str(),
                          g_fontSmall, tx, y + 55, COL_TEXT2);
        y += rowH;
    }
    draw_scrollbar(CX + CW - 22, CT + 14, CH - 28, total, PKG_VISIBLE, g_pkg_scroll);
}

static void draw_pkg_detail(void)
{
    draw_content_heading(T(K_DETAILS), NULL);
    draw_panel(CX, CT, CW, CH, COL_CARD);
    if (g_detail_pkg < 0 || g_detail_pkg >= (int)g_pkg_idx.packages.size()) {
        g_scene->DrawText(T(K_NO_PKGS_CAT), g_fontBody, CX + 36, CT + 80, COL_TEXT2);
        return;
    }
    int lineH = g_scene->LineHeight(g_fontSmall) + 10;
    int visible = (CH - 40) / lineH;
    int total = (int)g_detail_lines.size();
    clamp_scroll(&g_detail_scroll, total, visible);
    int y = CT + 40;
    for (int i = 0; i < visible; ++i) {
        int idx = g_detail_scroll + i;
        if (idx >= total) break;
        const DetailLine &dl = g_detail_lines[idx];
        if (!dl.text.empty())
            g_scene->DrawText(truncate_width(dl.text, g_fontSmall, CW - 90).c_str(),
                              g_fontSmall, CX + 36, y, dl.color);
        y += lineH;
    }
    if (total > visible)
        draw_scrollbar(CX + CW - 22, CT + 18, CH - 36, total, visible, g_detail_scroll);
}

/* ------------------------- JSON views ------------------------------ */

static std::string json_escape(const std::string &s)
{
    std::string out;
    out.reserve(s.size() + 8);
    for (size_t i = 0; i < s.size(); ++i) {
        unsigned char c = (unsigned char)s[i];
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                char buf[8];
                snprintf(buf, sizeof(buf), "\\u%04x", c);
                out += buf;
            } else {
                out += (char)c;
            }
            break;
        }
    }
    return out;
}

static void push_code_line(std::vector<std::string> &out, const std::string &raw,
                           const std::string &indent)
{
    const int maxW = CW - 110;
    if (g_scene->MeasureText(raw.c_str(), g_fontLog) <= maxW) {
        out.push_back(raw);
        return;
    }
    std::string cur;
    size_t i = 0;
    while (i < raw.size()) {
        size_t next = i + 1;
        while (next < raw.size() &&
               ((unsigned char)raw[next] & 0xC0) == 0x80)
            next++;
        std::string probe = cur + raw.substr(i, next - i);
        if (!cur.empty() &&
            g_scene->MeasureText(probe.c_str(), g_fontLog) > maxW) {
            out.push_back(cur);
            cur = indent + raw.substr(i, next - i);
        } else {
            cur = probe;
        }
        i = next;
    }
    if (!cur.empty()) out.push_back(cur);
}

static void open_pkg_json(void)
{
    if (g_detail_pkg < 0 || g_detail_pkg >= (int)g_pkg_idx.packages.size()) return;
    const PackageEntry *e = &g_pkg_idx.packages[g_detail_pkg];
    g_pkg_json_lines.clear();
    auto add = [&](const std::string &s) { push_code_line(g_pkg_json_lines, s, "        "); };
    add("{");
    add("  \"title_id\": \"" + json_escape(e->title_id) + "\",");
    add("  \"name\": \"" + json_escape(e->name) + "\",");
    add("  \"type\": \"" + json_escape(e->type.empty() ? e->kind : e->type) + "\",");
    add("  \"region\": \"" + json_escape(e->region) + "\",");
    add("  \"version\": \"" + json_escape(e->version) + "\",");
    add("  \"min_fw\": \"" + json_escape(e->min_fw) + "\",");
    char sz[64];
    snprintf(sz, sizeof(sz), "%llu", e->size);
    add(std::string("  \"size\": ") + sz + ",");
    add(std::string("  \"catalog\": \"") + json_escape(e->catalog) + "\",");
    add("  \"sources\": [");
    for (size_t i = 0; i < e->sources.size(); ++i) {
        const PkgSource &src = e->sources[i];
        add("    {");
        add("      \"access\": \"" + json_escape(src.access) + "\",");
        add("      \"urls\": [");
        add("        \"" + json_escape(src.url) + "\"");
        add(std::string("      ]") + (i + 1 < e->sources.size() ? "," : ""));
        add(std::string("    }") + (i + 1 < e->sources.size() ? "," : ""));
    }
    add("  ]");
    add("}");
    g_pkg_json_scroll = 0;
    g_screen = SCR_PKG_JSON;
    set_status(T(K_SHOW_JSON));
    g_dirty = true;
}

static void draw_pkg_json(void)
{
    draw_content_heading(T(K_JSON), NULL);
    draw_panel(CX, CT, CW, CH, COL_CARD);
    int lineH = 25;
    int visible = (CH - 36) / lineH;
    int total = (int)g_pkg_json_lines.size();
    clamp_scroll(&g_pkg_json_scroll, total, visible);
    int y = CT + 34;
    for (int i = 0; i < visible; ++i) {
        int idx = g_pkg_json_scroll + i;
        if (idx >= total) break;
        g_scene->DrawText(g_pkg_json_lines[idx].c_str(), g_fontLog, CX + 32, y,
                          COL_TEXT2);
        y += lineH;
    }
    if (total > visible)
        draw_scrollbar(CX + CW - 22, CT + 18, CH - 36, total, visible, g_pkg_json_scroll);
}

/* ------------------------- Sources -------------------------------- */

static void load_sources_ui(void)
{
    SscuSourceList list;
    sscu_load_sources(&list);
    g_sources.clear();
    g_source_labels.clear();
    for (int i = 0; i < list.count; ++i) {
        g_sources.push_back(list.items[i]);
        g_source_labels.push_back(list.labels[i]);
    }
    g_sources_sel = 0;
    g_sources_scroll = 0;
    g_sync_kv_buf.clear();
    char buf[8192];
    if (sscu_read_text_file(SSCU_LAST_SYNC_PATH, buf, sizeof(buf)) > 0)
        g_sync_kv_buf = buf;
}

static void save_sources_ui(void)
{
    SscuSourceList list;
    memset(&list, 0, sizeof(list));
    for (size_t i = 0; i < g_sources.size() && i < SSCU_MAX_CUSTOM; ++i) {
        int idx = list.count++;
        snprintf(list.items[idx], SSCU_SOURCE_MAX_LEN, "%s",
                 g_sources[i].c_str());
        if (i < g_source_labels.size())
            snprintf(list.labels[idx], SSCU_SOURCE_LABEL_MAX_LEN, "%s",
                     g_source_labels[i].c_str());
    }
    sscu_save_sources(&list);
}

static std::string source_auto_name(const std::string &source)
{
    std::string work = source;
    size_t cut = work.find_first_of("?#");
    if (cut != std::string::npos) work = work.substr(0, cut);
    std::string base;
    bool is_url = (work.compare(0, 7, "http://") == 0 ||
                   work.compare(0, 8, "https://") == 0);
    if (is_url) {
        size_t scheme = work.find("://");
        size_t p = scheme == std::string::npos ? 0 : scheme + 3;
        size_t slash = work.find('/', p);
        if (slash != std::string::npos) {
            size_t last = work.find_last_of('/');
            base = (last == std::string::npos) ? std::string()
                                               : work.substr(last + 1);
        }
    } else {
        size_t last = work.find_last_of('/');
        base = (last == std::string::npos) ? work : work.substr(last + 1);
    }
    if (base.size() > 5 &&
        base.compare(base.size() - 5, 5, ".json") == 0)
        base.erase(base.size() - 5);
    if (base.empty()) return source;
    return base;
}

static std::string source_primary_name(int idx)
{
    if (idx >= 0 && idx < (int)g_source_labels.size() &&
        !g_source_labels[idx].empty()) {
        return g_source_labels[idx];
    }
    if (idx < 0 || idx >= (int)g_sources.size()) return "";
    return source_auto_name(g_sources[idx]);
}

static std::string source_last_status(const std::string &source, int idx)
{
    char name[64];
    sscu_derive_custom_name(source.c_str(), idx, name, sizeof(name));
    std::string key = std::string("source_custom=") + name + ":";
    size_t pos = g_sync_kv_buf.find(key);
    if (pos == std::string::npos) return "";
    size_t start = pos + key.size();
    size_t end = g_sync_kv_buf.find('\n', start);
    if (end == std::string::npos) end = g_sync_kv_buf.size();
    std::string st = g_sync_kv_buf.substr(start, end - start);
    if (!st.empty() && st.back() == '\r') st.pop_back();
    return st;
}

static void open_sources(void)
{
    if (!phone_server_running()) phone_server_start();
    load_sources_ui();
    g_screen = SCR_SOURCES;
    char st[120];
    snprintf(st, sizeof(st), T(K_FMT_SOURCES), (int)g_sources.size());
    set_status(st);
    g_dirty = true;
}

static void open_edit_source(void);

static void open_input_keyboard(void)
{
    g_kb_mode = 0;
    if ((int)g_sources.size() >= SSCU_MAX_CUSTOM) {
        set_status(T(K_SRC_LIMIT));
        g_dirty = true;
        return;
    }
    g_input_text = "https://";
    g_input_error.clear();
    g_kb_row = 2; /* qwerty row: type right away, or press Clear/OK below */
    g_kb_col = 0;
    g_screen = SCR_INPUT;
    set_status(T(K_KB_TITLE));
    g_dirty = true;
}

static void open_edit_source(void)
{
    g_kb_mode = 1;
    g_input_text = g_base_url;
    g_input_error.clear();
    g_kb_row = 5; /* actions row: X saves, O cancels */
    g_kb_col = 2;
    g_screen = SCR_INPUT;
    set_status(T(K_EDIT_SOURCE_TITLE));
    g_dirty = true;
}

static void delete_selected_source(void)
{
    if (g_sources.empty() || g_sources_sel < 0 ||
        g_sources_sel >= (int)g_sources.size())
        return;
    g_sources.erase(g_sources.begin() + g_sources_sel);
    if (g_sources_sel < (int)g_source_labels.size())
        g_source_labels.erase(g_source_labels.begin() + g_sources_sel);
    if (g_sources_sel >= (int)g_sources.size())
        g_sources_sel = (int)g_sources.size() - 1;
    if (g_sources_sel < 0) g_sources_sel = 0;
    g_sources_scroll = 0;
    save_sources_ui();
    set_status(T(K_SRC_DELETED));
    g_dirty = true;
}

static void open_example_json(void)
{
    static const char *RAW[] = {
        "{",
        "  \"format\": \"secret-stash-catalog\",",
        "  \"version\": 1,",
        "  \"titles\": {",
        "    \"MYGAME01\": {",
        "      \"region\": \"E\",",
        "      \"info\": {",
        "        \"name\": \"My Example Game\",",
        "        \"type\": \"game\"",
        "      },",
        "      \"game\": [",
        "        {",
        "          \"version\": \"1.0\",",
        "          \"min_fw\": \"4.55\",",
        "          \"size\": 123456789,",
        "          \"sources\": [",
        "            {",
        "              \"access\": \"direct\",",
        "              \"urls\": [",
        "                \"https://example.com/MyGame.pkg\"",
        "              ]",
        "            }",
        "          ]",
        "        }",
        "      ]",
        "    }",
        "  }",
        "}",
    };
    g_example_lines.clear();
    for (size_t i = 0; i < sizeof(RAW) / sizeof(RAW[0]); ++i)
        push_code_line(g_example_lines, RAW[i], "                ");
    g_example_scroll = 0;
    g_screen = SCR_JSON_EXAMPLE;
    set_status(T(K_VIEW_EXAMPLE));
    g_dirty = true;
}

static void draw_example_json(void)
{
    draw_content_heading(T(K_VIEW_EXAMPLE), "secret-stash-catalog v1");
    draw_panel(CX, CT, CW, CH, COL_CARD);
    int lineH = 25;
    int visible = (CH - 36) / lineH;
    int total = (int)g_example_lines.size();
    clamp_scroll(&g_example_scroll, total, visible);
    int y = CT + 34;
    for (int i = 0; i < visible; ++i) {
        int idx = g_example_scroll + i;
        if (idx >= total) break;
        g_scene->DrawText(g_example_lines[idx].c_str(), g_fontLog, CX + 32, y,
                          COL_TEXT2);
        y += lineH;
    }
    if (total > visible)
        draw_scrollbar(CX + CW - 22, CT + 18, CH - 36, total, visible, g_example_scroll);
}

static void draw_sources(void)
{
    draw_content_heading(T(K_SOURCES), NULL);
    int total = (int)g_sources.size();
    const int listW = 1060;

    draw_panel(CX, CT, listW, 262, COL_CARD);
    if (total == 0) {
        g_scene->DrawText(T(K_SRC_EMPTY1), g_fontBody, CX + 32, CT + 92, COL_TEXT2);
        draw_button_icon(CX + 32, CT + 144, BI_SQUARE);
        g_scene->DrawText(T(K_SRC_EMPTY2), g_fontBody, CX + 76, CT + 153, COL_TEXT);
    } else {
        if (g_sources_sel < g_sources_scroll) g_sources_scroll = g_sources_sel;
        if (g_sources_sel >= g_sources_scroll + SOURCES_VISIBLE)
            g_sources_scroll = g_sources_sel - SOURCES_VISIBLE + 1;
        int rowH = 80;
        int y = CT + 10;
        for (int r = 0; r < SOURCES_VISIBLE; ++r) {
            int idx = g_sources_scroll + r;
            if (idx >= total) break;
            const std::string &src = g_sources[idx];
            bool sel = (idx == g_sources_sel);
            if (sel) {
                g_scene->DrawRectangle(CX + 12, y, listW - 24, rowH - 6, COL_SEL);
                g_scene->DrawRectangle(CX + 12, y, 4, rowH - 6, COL_ACCENT);
            } else {
                g_scene->DrawRectangle(CX + 12, y + rowH - 7, listW - 24, 1, COL_BORDER);
            }
            std::string primary = source_primary_name(idx);
            std::string shown = truncate_width(primary, g_fontBody, listW - 80);
            g_scene->DrawText(shown.c_str(), g_fontBody, CX + 38, y + 32, COL_TEXT);
            std::string status;
            const std::string dot = "  \xE2\x80\xA2  ";
            bool is_url = (src.compare(0, 7, "http://") == 0 ||
                           src.compare(0, 8, "https://") == 0);
            Color subc = COL_TEXT2;
            if (is_url) {
                status = T(K_URL);
                std::string lst = source_last_status(src, idx);
                if (lst.empty()) status += dot + T(K_NOT_SYNCED);
                else {
                    status += dot + T(K_LAST) + " ";
                    if (lst == "remote") { status += T(K_DL); subc = COL_OK; }
                    else if (lst == "local") { status += T(K_COPIED); subc = COL_OK; }
                    else { status += T(K_FAILED); subc = COL_FAIL; }
                }
            } else {
                unsigned long long fsz = 0;
                if (sscu_file_stat(src.c_str(), &fsz, NULL)) {
                    char sbuf[48];
                    format_size(fsz, sbuf, sizeof(sbuf));
                    status = std::string(T(K_LOCAL_FILE)) + dot + sbuf;
                    subc = COL_OK;
                } else {
                    status = std::string(T(K_LOCAL_FILE)) + dot + T(K_FILE_MISSING);
                    subc = COL_FAIL;
                }
            }
            int statusW = g_scene->MeasureText(status.c_str(), g_fontSmall);
            int dotW = g_scene->MeasureText(dot.c_str(), g_fontSmall);
            int urlMax = listW - 80 - statusW - dotW;
            if (urlMax < 60) urlMax = 60;
            std::string sub = truncate_width(src, g_fontSmall, urlMax) +
                              dot + status;
            g_scene->DrawText(truncate_width(sub, g_fontSmall, listW - 80).c_str(),
                              g_fontSmall, CX + 38, y + 58, subc);
            y += rowH;
        }
        if (total > SOURCES_VISIBLE)
            draw_scrollbar(CX + listW - 18, CT + 14, 234, total, SOURCES_VISIBLE,
                           g_sources_scroll);
    }

    /* 3 short steps + dark inline JSON example */
    int sy0 = CT + 322;
    g_scene->DrawText(T(K_STEP1), g_fontSmall, CX + 8, sy0, COL_TEXT2);
    g_scene->DrawText(T(K_STEP2), g_fontSmall, CX + 8, sy0 + 32, COL_TEXT2);
    g_scene->DrawText(T(K_STEP3), g_fontSmall, CX + 8, sy0 + 64, COL_ACCENT2);

    static const char *SAMPLE[] = {
        "{",
        "  \"format\": \"secret-stash-catalog\",",
        "  \"version\": 1,",
        "  \"titles\": {",
        "    \"MYGAME01\": {",
        "      \"info\": { \"name\": \"My Game\" },",
        "      \"game\": [{ \"version\": \"1.0\", \"size\": 123,",
        "        \"sources\": [{ \"access\": \"direct\", \"urls\": [",
        "          \"https://example.com/a.pkg\"] }] }]",
        "    } } }",
    };
    int codeY = CT + 414;
    int codeH = 266;
    g_scene->DrawRectangle(CX, codeY, listW, codeH, COL_CODE_BG);
    draw_rect_outline(CX, codeY, listW, codeH, 1, COL_BORDER);
    for (size_t i = 0; i < sizeof(SAMPLE) / sizeof(SAMPLE[0]); ++i) {
        if ((int)i >= 10) break;
        g_scene->DrawText(SAMPLE[i], g_fontLog, CX + 24,
                          codeY + 30 + (int)i * 22, COL_CODE_TEXT);
    }

    /* Right column: Add from phone QR card (left 1060 + gap 40 + right 620) */
    const int rx = CX + 1100, rw = CW - 1100;
    draw_panel(rx, CT, rw, CH, COL_CARD);
    g_scene->DrawText(T(K_PHONE_TITLE), g_fontH2, rx + 28, CT + 50, COL_TEXT);
    g_scene->DrawRectangle(rx + 28, CT + 66, rw - 56, 1, COL_BORDER);
    int centerX = rx + rw / 2;
    const int qrCard = 260;
    const int qx = centerX - qrCard / 2;
    const int qy = CT + 188;
    if (phone_server_running() && phone_server_url()[0] &&
        strchr(phone_server_url(), '<') == NULL) {
        const char *url = phone_server_url();
        ensure_qr(url);
        if (g_qr_ok && g_qr_size > 0) {
            const Color white = { 255, 255, 255 };
            const Color black = { 0, 0, 0 };
            g_scene->DrawRoundedRect(qx, qy, qrCard, qrCard, 12, white);
            int modules = g_qr_size + 8;
            int px = (qrCard - 24) / modules;
            if (px < 2) px = 2;
            int total_px = px * modules;
            int ox = qx + (qrCard - total_px) / 2;
            int oy = qy + (qrCard - total_px) / 2;
            for (int my = 0; my < g_qr_size; ++my) {
                for (int mx = 0; mx < g_qr_size; ++mx) {
                    if (qrcodegen_getModule(g_qr_buf, mx, my))
                        g_scene->DrawRectangle(ox + (mx + 4) * px,
                                               oy + (my + 4) * px,
                                               px, px, black);
                }
            }
        }
        std::string urlCut = truncate_width(url, g_fontBody, rw - 56);
        int uw = g_scene->MeasureText(urlCut.c_str(), g_fontBody);
        g_scene->DrawText(urlCut.c_str(), g_fontBody, centerX - uw / 2,
                          qy + qrCard + 46, COL_TEXT);
        std::string hint = truncate_width(T(K_PHONE_HINT), g_fontSmall, rw - 56);
        int hw = g_scene->MeasureText(hint.c_str(), g_fontSmall);
        g_scene->DrawText(hint.c_str(), g_fontSmall, centerX - hw / 2,
                          qy + qrCard + 86, COL_ACCENT2);
        std::string wifi = truncate_width(T(K_PHONE_WIFI), g_fontSmall, rw - 56);
        int ww = g_scene->MeasureText(wifi.c_str(), g_fontSmall);
        g_scene->DrawText(wifi.c_str(), g_fontSmall, centerX - ww / 2,
                          qy + qrCard + 120, COL_MUTED);
    } else if (phone_server_running() && phone_server_url()[0]) {
        const char *url = phone_server_url();
        int uw = g_scene->MeasureText(url, g_fontBody);
        g_scene->DrawText(url, g_fontBody, centerX - uw / 2, CT + 340, COL_TEXT);
        const char *hint = T(K_PHONE_SET_IP);
        int hw = g_scene->MeasureText(hint, g_fontSmall);
        g_scene->DrawText(hint, g_fontSmall, centerX - hw / 2, CT + 386, COL_WARN);
    } else {
        const char *err = phone_server_error();
        bool no_net = err && (strstr(err, "LAN") || strstr(err, "network"));
        const char *msg = T(no_net ? K_PHONE_NO_NET : K_PHONE_UNAVAILABLE);
        int mw = g_scene->MeasureText(msg, g_fontBody);
        g_scene->DrawText(msg, g_fontBody, centerX - mw / 2, CT + 340, COL_WARN);
    }
}

/* ------------------------- Keyboard ------------------------------- */

struct KeyRowDef {
    int count;
    const char *keys[12];
    bool wide;
};

static void kb_rows(std::vector<KeyRowDef> &rows)
{
    static const char *qkeys[] = { "https://", "http://", "/data/", "/mnt/", ".json" };
    static const char *r0[] = { "1","2","3","4","5","6","7","8","9","0","-","." };
    static const char *r1[] = { "q","w","e","r","t","y","u","i","o","p",":","/" };
    static const char *r2[] = { "a","s","d","f","g","h","j","k","l","_","?","&" };
    static const char *r3[] = { "z","x","c","v","b","n","m",",","=","+","%","#" };
    static const char *acts[] = { "Backspace", "Clear", "OK", "Cancel" };
    rows.clear();
    KeyRowDef q;
    q.count = 5;
    q.wide = true;
    for (int i = 0; i < 5; ++i) q.keys[i] = qkeys[i];
    rows.push_back(q);
    const char **chars[] = { r0, r1, r2, r3 };
    for (int r = 0; r < 4; ++r) {
        KeyRowDef k;
        k.count = 12;
        k.wide = false;
        for (int i = 0; i < 12; ++i) k.keys[i] = chars[r][i];
        rows.push_back(k);
    }
    KeyRowDef a;
    a.count = 4;
    a.wide = true;
    for (int i = 0; i < 4; ++i) a.keys[i] = acts[i];
    rows.push_back(a);
}

static const char *kb_key_label(const char *raw)
{
    if (strcmp(raw, "Backspace") == 0) return T(K_KB_BACKSPACE);
    if (strcmp(raw, "Clear") == 0) return T(K_KB_CLEAR);
    if (strcmp(raw, "OK") == 0) return T(K_KB_OK);
    if (strcmp(raw, "Cancel") == 0) return T(K_KB_CANCEL);
    return raw;
}

static void handle_kb_key(const char *raw)
{
    if (strcmp(raw, "OK") == 0 && g_kb_mode == 1) {
        if (!sscu_save_base_url_override(g_input_text.c_str())) {
            g_input_error = T(K_INVALID_URL);
            set_status(T(K_INVALID_URL));
            g_dirty = true;
            return;
        }
        sscu_log("INFO", "update source saved base_url=%s", g_input_text.c_str());
        g_kb_mode = 0;
        refresh_config_summary();
        g_screen = SCR_INFO;
        set_status(T(K_SAVED));
        g_dirty = true;
        return;
    }
    if (strcmp(raw, "OK") == 0) {
        if (!sscu_validate_source(g_input_text.c_str())) {
            g_input_error = T(K_SRC_INVALID);
            set_status(T(K_SRC_INVALID));
            g_dirty = true;
            return;
        }
        for (size_t i = 0; i < g_sources.size(); ++i) {
            if (g_sources[i] == g_input_text) {
                g_input_error = T(K_SRC_DUP);
                set_status(T(K_SRC_DUP));
                g_dirty = true;
                return;
            }
        }
        if ((int)g_sources.size() >= SSCU_MAX_CUSTOM) {
            g_input_error = T(K_SRC_LIMIT);
            set_status(T(K_SRC_LIMIT));
            g_dirty = true;
            return;
        }
        g_sources.push_back(g_input_text);
        g_source_labels.push_back("");
        save_sources_ui();
        load_sources_ui();
        g_sources_sel = (int)g_sources.size() - 1;
        g_screen = SCR_SOURCES;
        set_status(T(K_SRC_ADDED_INFO));
        g_dirty = true;
    } else if (strcmp(raw, "Cancel") == 0) {
        if (g_kb_mode == 0) load_sources_ui();
        g_screen = g_kb_mode == 1 ? SCR_INFO : SCR_SOURCES;
        set_status(g_kb_mode == 1 ? T(K_NAV_INFO) : T(K_SOURCES));
        g_kb_mode = 0;
        g_dirty = true;
    } else if (strcmp(raw, "Backspace") == 0) {
        while (!g_input_text.empty() &&
               ((unsigned char)g_input_text.back() & 0xC0) == 0x80)
            g_input_text.pop_back();
        if (!g_input_text.empty()) g_input_text.pop_back();
        g_input_error.clear();
        g_dirty = true;
    } else if (strcmp(raw, "Clear") == 0) {
        g_input_text.clear();
        g_input_error.clear();
        g_dirty = true;
    } else {
        if (g_input_text.size() + strlen(raw) < 240) {
            g_input_text += raw;
            g_input_error.clear();
            g_dirty = true;
        }
    }
}

static void draw_input(void)
{
    draw_content_heading(g_kb_mode == 1 ? T(K_EDIT_SOURCE_TITLE) : T(K_KB_TITLE),
                         NULL);
    draw_panel(CX, CT, CW, CH, COL_CARD);

    g_scene->DrawRectangle(CX + 34, CT + 34, CW - 68, 98, COL_CODE_BG);
    draw_rect_outline(CX + 34, CT + 34, CW - 68, 98, 1, COL_BORDER);
    if (g_input_text.empty()) {
        std::string ph = std::string(g_kb_mode == 1 ? T(K_BASE_PLACEHOLDER)
                                                     : T(K_KB_PLACEHOLDER)) + "|";
        g_scene->DrawText(truncate_width(ph, g_fontH2, CW - 104).c_str(), g_fontH2,
                          CX + 54, CT + 102, COL_MUTED);
    } else {
        std::string shown = g_input_text;
        if (g_scene->MeasureText((shown + "|").c_str(), g_fontH2) > CW - 104) {
            while (shown.size() > 4 &&
                   g_scene->MeasureText(("..." + shown + "|").c_str(), g_fontH2) > CW - 104)
                shown.erase(0, 1);
            shown = "..." + shown;
        }
        shown += "|";
        g_scene->DrawText(shown.c_str(), g_fontH2, CX + 54, CT + 102, COL_TEXT);
    }
    if (!g_input_error.empty()) {
        g_scene->DrawText(truncate_width(g_input_error, g_fontSmall, CW - 68).c_str(),
                          g_fontSmall, CX + 34, CT + 168, COL_FAIL);
    }

    std::vector<KeyRowDef> rows;
    kb_rows(rows);
    int areaX = CX + 34, areaW = CW - 68;
    int y = CT + 200;
    if (g_kb_row < 0) g_kb_row = 0;
    if (g_kb_row >= (int)rows.size()) g_kb_row = (int)rows.size() - 1;
    if (g_kb_col < 0) g_kb_col = 0;
    if (g_kb_col >= rows[g_kb_row].count) g_kb_col = rows[g_kb_row].count - 1;
    for (int r = 0; r < (int)rows.size(); ++r) {
        int h = r == 0 ? 56 : (r == 5 ? 66 : 62);
        int gap = 8;
        int count = rows[r].count;
        int cellW = (areaW - gap * (count - 1)) / count;
        for (int c = 0; c < count; ++c) {
            int x = areaX + c * (cellW + gap);
            bool sel = (r == g_kb_row && c == g_kb_col);
            g_scene->DrawRectangle(x, y, cellW, h,
                                   sel ? COL_CARD_HI : COL_CARD);
            if (sel) draw_rect_outline(x, y, cellW, h, 2, COL_ACCENT);
            else g_scene->DrawRectangle(x, y, cellW, 1, COL_BORDER);
            const char *raw = rows[r].keys[c];
            const char *lbl = kb_key_label(raw);
            FT_Face face = (strlen(lbl) > 5) ? g_fontSmall :
                           (r >= 1 && r <= 4 ? g_fontBody : g_fontSmall);
            int tw = g_scene->MeasureText(lbl, face);
            g_scene->DrawText(lbl, face, x + (cellW - tw) / 2, y + h / 2 + 9,
                              sel ? COL_TEXT : COL_TEXT2);
        }
        y += h + gap;
    }
}

/* ------------------------- Logs / Checks / About ------------------- */

static void load_log_tail(void)
{
    g_log_lines.clear();
    g_log_scroll = 0;
    FILE *f = fopen(SSCU_LOG_PATH, "rb");
    if (!f) return;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return;
    }
    long sz = ftell(f);
    if (sz <= 0) {
        fclose(f);
        return;
    }
    long start = sz > 131072 ? sz - 131072 : 0;
    fseek(f, start, SEEK_SET);
    std::string content;
    content.resize((size_t)(sz - start));
    size_t n = fread(&content[0], 1, content.size(), f);
    content.resize(n);
    fclose(f);
    if (start > 0) {
        size_t nl = content.find('\n');
        if (nl != std::string::npos) content.erase(0, nl + 1);
    }
    size_t pos = 0;
    while (pos < content.size()) {
        size_t nl = content.find('\n', pos);
        std::string line = (nl == std::string::npos) ? content.substr(pos)
                                                     : content.substr(pos, nl - pos);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty()) g_log_lines.push_back(line);
        if (nl == std::string::npos) break;
        pos = nl + 1;
    }
    if (g_log_lines.size() > 240)
        g_log_lines.erase(g_log_lines.begin(), g_log_lines.end() - 240);
}

static void open_logs(void)
{
    load_log_tail();
    g_screen = SCR_LOGS;
    char st[128];
    snprintf(st, sizeof(st), T(K_FMT_LOGS), (int)g_log_lines.size());
    set_status(st);
    g_dirty = true;
}

static void open_info(void)
{
    memset(&g_checks_res, 0, sizeof(g_checks_res));
    sscu_run_checks(&g_checks_res);
    load_log_tail();
    g_info_scroll = 0;
    g_screen = SCR_INFO;
    set_status(T(K_NAV_INFO));
    g_dirty = true;
}

struct InfoRow {
    int kind;
    std::string text;
    std::string text2;
    Color color;
    int h;
    int status;
};

enum { IR_TEXT = 0, IR_HEAD, IR_LANG, IR_BADGES, IR_CHECK, IR_LOG, IR_GAP };

static void info_add_wrapped(std::vector<InfoRow> &rows, const std::string &txt,
                             Color c, int maxW, int maxLines)
{
    std::vector<std::string> lines = wrap_lines(txt, g_fontSmall, maxW);
    int count = 0;
    for (size_t i = 0; i < lines.size() && count < maxLines; ++i, ++count) {
        InfoRow r;
        r.kind = IR_TEXT;
        r.text = lines[i];
        r.color = c;
        r.h = 30;
        r.status = 0;
        rows.push_back(r);
    }
}

static void build_info_rows(std::vector<InfoRow> &rows)
{
    rows.clear();
    InfoRow r;
    auto head = [&](const char *title) {
        r = InfoRow{};
        r.kind = IR_HEAD;
        r.text = title;
        r.color = COL_ACCENT2;
        r.h = 48;
        rows.push_back(r);
    };
    auto text = [&](const std::string &t, Color c) {
        r = InfoRow{};
        r.kind = IR_TEXT;
        r.text = t;
        r.color = c;
        r.h = 30;
        rows.push_back(r);
    };
    auto gap = [&](int h) {
        r = InfoRow{};
        r.kind = IR_GAP;
        r.h = h;
        rows.push_back(r);
    };

    /* ABOUT */
    head(T(K_ABOUT));
    text(std::string(T(K_PROGRAM)) + ": Secret Stash Catalogs Updater", COL_TEXT);
    text(std::string(T(K_VERSION)) + ": " + SSCU_VERSION + "   TITLE_ID: " + SSCU_TITLE_ID, COL_TEXT2);
    text(std::string(T(K_PURPOSE)) + ": " + T(K_PURPOSE_TEXT), COL_TEXT2);
    r = InfoRow{};
    r.kind = IR_LANG;
    r.text = std::string(T(K_LANGUAGE)) + ": " + LANG_NAMES[g_lang];
    r.color = COL_TEXT;
    r.h = 48;
    rows.push_back(r);
    {
        std::string src = std::string(T(K_UPDATE_SOURCE)) + ": " + g_base_url;
        if (g_mirror_url[0]) src += "  |  " + std::string(g_mirror_url);
        info_add_wrapped(rows, src, COL_ACCENT2, CW - 90, 2);
    }
    {
        std::string bs = std::string(T(K_BOOTSTRAP)) + ": " + g_bootstrap_type;
        if (g_bootstrap_target[0]) bs += " " + std::string(g_bootstrap_target);
        info_add_wrapped(rows, bs, COL_TEXT2, CW - 90, 2);
    }
    info_add_wrapped(rows, std::string(T(K_PATHS)) +
                     ": /data/SecretStash/catalogs, " SSCU_UPDATER_DIR,
                     COL_TEXT2, CW - 90, 2);
    text(std::string(T(K_CREDITS)) + ": " + T(K_CREDITS_TEXT), COL_MUTED);
    gap(14);

    /* CHECKS */
    head(T(K_CHECKS));
    r = InfoRow{};
    r.kind = IR_BADGES;
    r.h = 46;
    rows.push_back(r);
    if (g_checks_res.check_count == 0) {
        text(T(K_CHECKS_EMPTY), COL_TEXT2);
    } else {
        for (int i = 0; i < g_checks_res.check_count; ++i) {
            const SscuCheck *c = &g_checks_res.checks[i];
            r = InfoRow{};
            r.kind = IR_CHECK;
            r.text = c->name;
            r.text2 = c->detail;
            r.status = c->status;
            r.h = 58;
            rows.push_back(r);
        }
    }
    gap(14);

    /* LOGS */
    head(T(K_LOGS));
    {
        int total = (int)g_log_lines.size();
        int start = total > 25 ? total - 25 : 0;
        char range[500];
        if (total > 0)
            snprintf(range, sizeof(range), "%s %d-%d %s %d  \xE2\x80\xA2  %s",
                     T(K_LINES), start + 1, total, T(K_OF), total, SSCU_LOG_PATH);
        else
            snprintf(range, sizeof(range), "%s", SSCU_LOG_PATH);
        text(range, COL_MUTED);
        if (total == 0) {
            text(T(K_LOGS_EMPTY1), COL_TEXT2);
        } else {
            for (int i = start; i < total; ++i) {
                Color c = COL_TEXT2;
                if (g_log_lines[i].find("[ERROR]") != std::string::npos) c = COL_FAIL;
                else if (g_log_lines[i].find("[WARN]") != std::string::npos) c = COL_WARN;
                else if (g_log_lines[i].find("[CHECK]") != std::string::npos) c = COL_ACCENT2;
                r = InfoRow{};
                r.kind = IR_LOG;
                r.text = truncate_width(g_log_lines[i], g_fontLog, CW - 96);
                r.color = c;
                r.h = 25;
                rows.push_back(r);
            }
        }
    }
}

static int info_max_start(const std::vector<InfoRow> &rows)
{
    int avail = CH - 16;
    int acc = 0;
    int first = (int)rows.size();
    for (int i = (int)rows.size() - 1; i >= 0; --i) {
        if (acc + rows[i].h > avail) break;
        acc += rows[i].h;
        first = i;
    }
    if (first == (int)rows.size()) return 0;
    return first;
}

static void info_clamp_scroll(void)
{
    std::vector<InfoRow> rows;
    build_info_rows(rows);
    int maxStart = info_max_start(rows);
    if (g_info_scroll < 0) g_info_scroll = 0;
    if (g_info_scroll > maxStart) g_info_scroll = maxStart;
}

static void draw_info(void)
{
    char sub[200];
    snprintf(sub, sizeof(sub), "%s  \xE2\x80\xA2  %s  \xE2\x80\xA2  %s",
             T(K_ABOUT), T(K_CHECKS), T(K_LOGS));
    draw_content_heading(T(K_NAV_INFO), sub);
    draw_panel(CX, CT, CW, CH, COL_CARD);

    std::vector<InfoRow> rows;
    build_info_rows(rows);
    int maxStart = info_max_start(rows);
    if (g_info_scroll < 0) g_info_scroll = 0;
    if (g_info_scroll > maxStart) g_info_scroll = maxStart;

    int totalH = 0;
    int offsetH = 0;
    for (int i = 0; i < (int)rows.size(); ++i) {
        if (i < g_info_scroll) offsetH += rows[i].h;
        totalH += rows[i].h;
    }

    int y = CT + 8;
    int bottom = CB - 8;
    for (int i = g_info_scroll; i < (int)rows.size(); ++i) {
        const InfoRow &row = rows[i];
        if (y + row.h > bottom + 8) break;
        switch (row.kind) {
        case IR_GAP:
            break;
        case IR_HEAD:
            g_scene->DrawText(row.text.c_str(), g_fontBody, CX + 32, y + 32,
                              COL_ACCENT2);
            g_scene->DrawRectangle(CX + 32, y + 40, CW - 64, 1, COL_BORDER);
            break;
        case IR_LANG: {
            g_scene->DrawRectangle(CX + 16, y, CW - 32, 40, COL_SEL);
            g_scene->DrawRectangle(CX + 16, y, 4, 40, COL_ACCENT);
            g_scene->DrawText(truncate_width(row.text, g_fontSmall, CW - 280).c_str(),
                              g_fontSmall, CX + 32, y + 27, COL_TEXT);
            const char *hintTxt = T(K_CHANGE);
            int tw = g_scene->MeasureText(hintTxt, g_fontSmall);
            int textX = CX + CW - 30 - tw;
            draw_button_icon(textX - 42, y + 20, BI_DPAD_H);
            g_scene->DrawText(hintTxt, g_fontSmall, textX, y + 27, COL_TEXT2);
            break;
        }
        case IR_BADGES: {
            char b1[64], b2[96], b3[64];
            snprintf(b1, sizeof(b1), "OK: %d", g_checks_res.checks_ok);
            snprintf(b2, sizeof(b2), "%s: %d", T(K_WARN_L), g_checks_res.checks_warn);
            snprintf(b3, sizeof(b3), "%s: %d", T(K_ERR2), g_checks_res.checks_fail);
            int w1 = g_scene->MeasureText(b1, g_fontTiny) + 28;
            int w2 = g_scene->MeasureText(b2, g_fontTiny) + 28;
            int w3 = g_scene->MeasureText(b3, g_fontTiny) + 28;
            int bx = CX + 32;
            draw_status_badge(bx, y + 6, b1, COL_OK, w1);
            draw_status_badge(bx + w1 + 12, y + 6, b2, COL_WARN, w2);
            draw_status_badge(bx + w1 + w2 + 24, y + 6, b3, COL_FAIL, w3);
            break;
        }
        case IR_CHECK: {
            Color sc = row.status == SSCU_CHK_OK ? COL_OK :
                       (row.status == SSCU_CHK_WARN ? COL_WARN : COL_FAIL);
            draw_status_badge(CX + 32, y + 8, sscu_check_label(row.status), sc, 86);
            g_scene->DrawText(truncate_width(row.text, g_fontSmall, CW - 190).c_str(),
                              g_fontSmall, CX + 140, y + 28, COL_TEXT);
            g_scene->DrawText(truncate_width(row.text2, g_fontTiny, CW - 190).c_str(),
                              g_fontTiny, CX + 140, y + 52, COL_MUTED);
            break;
        }
        case IR_LOG:
            g_scene->DrawText(row.text.c_str(), g_fontLog, CX + 32, y + 19, row.color);
            break;
        case IR_TEXT:
        default:
            g_scene->DrawText(truncate_width(row.text, g_fontSmall, CW - 80).c_str(),
                              g_fontSmall, CX + 32, y + 22, row.color);
            break;
        }
        y += row.h;
    }

    int trackY = CT + 16, trackH = CH - 32;
    if (totalH <= CH - 16) {
        draw_scrollbar(CX + CW - 20, trackY, trackH, 1, 1, 0);
    } else {
        int thumbH = (trackH * (CH - 16)) / totalH;
        if (thumbH < 40) thumbH = 40;
        int ty = trackY;
        int scrollable = totalH - (CH - 16);
        if (scrollable > 0) ty += ((trackH - thumbH) * offsetH) / scrollable;
        g_scene->DrawRectangle(CX + CW - 20, trackY, 10, trackH, COL_CARD_HI);
        g_scene->DrawRectangle(CX + CW - 20, ty, 10, thumbH, COL_ACCENT2);
    }
}

static void draw_result(void)
{
    draw_content_heading(T(K_RESULT), NULL);
    draw_panel(CX, CT, CW, CH, COL_CARD);
    if (!g_has_result) {
        g_scene->DrawText(T(K_NO_SYNC1), g_fontBody, CX + 36, CT + 100, COL_TEXT2);
        return;
    }
    const SscuSyncResult *r = &g_last_result;
    bool warn = (r->fail > 0 || r->checks_warn > 0 || r->checks_fail > 0 ||
                 (r->app_state != SSCU_APP_NONE &&
                  r->app_state != SSCU_APP_INSTALLED_PENDING));
    const char *head = warn ? T(K_WARNING) : T(K_DONE);
    Color hc = warn ? COL_WARN : COL_OK;
    g_scene->DrawText(head, g_fontHeadline, CX + 36, CT + 96, hc);

    int y = CT + 180;
    int shown = r->catalog_count < 8 ? r->catalog_count : 8;
    for (int i = 0; i < shown; ++i) {
        char row[300];
        std::string label = r->catalogs[i].name;
        snprintf(row, sizeof(row), "%s: %s", label.c_str(),
                 file_status_label(r->catalogs[i].status));
        g_scene->DrawText(truncate_width(row, g_fontBody, CW - 80).c_str(),
                          g_fontBody, CX + 38, y,
                          file_status_color(r->catalogs[i].status));
        y += 44;
    }
    y += 30;

    char appbuf[400];
    snprintf(appbuf, sizeof(appbuf), "%s", app_state_line(r).c_str());
    y = draw_wrapped(appbuf, g_fontSmall, CX + 38, y, CW - 80,
                     app_state_color(r), 2);
    y += 12;

    char chk[300];
    snprintf(chk, sizeof(chk), "%s: %d OK, %d %s, %d %s", T(K_CHECKS),
             r->checks_ok, r->checks_warn, T(K_WARN_L), r->checks_fail,
             T(K_ERR2));
    g_scene->DrawText(truncate_width(chk, g_fontBody, CW - 80).c_str(), g_fontBody,
                      CX + 38, y,
                      r->checks_fail ? COL_FAIL : (r->checks_warn ? COL_WARN : COL_OK));

    g_scene->DrawText(T(K_RES_REMEMBER), g_fontSmall, CX + 38, CB - 60, COL_ACCENT2);
    g_scene->DrawText(T(K_LOG_DETAILS), g_fontTiny, CX + 38, CB - 26, COL_MUTED);
}

static void draw_syncing(void)
{
    draw_content_heading(T(K_SYNC), NULL);
    draw_panel(CX, CT, CW, CH, COL_CARD);
    draw_wrapped(g_sync_msg, g_fontH2, CX + 50, CT + 100, CW - 100, COL_TEXT, 4);

    char stage[200];
    snprintf(stage, sizeof(stage), "%s: %s", T(K_STAGE), g_sync_stage_msg);
    g_scene->DrawText(truncate_width(stage, g_fontSmall, CW - 220).c_str(),
                      g_fontSmall, CX + 50, CT + 270, COL_ACCENT2);

    int sx = CX + CW - 220;
    for (int i = 0; i < 7; ++i) {
        Color c = i == g_sync_stage ? COL_ACCENT2 :
                  (i < g_sync_stage ? COL_ACCENT : COL_CARD_HI);
        g_scene->DrawRectangle(sx + i * 24, CT + 254, 18, 8, c);
    }

    int bx = CX + 50, by = CT + 360, bw = CW - 100, bh = 44;
    g_scene->DrawRectangle(bx, by, bw, bh, COL_CARD_HI);
    if (g_sync_pct < 0) g_sync_pct = 0;
    if (g_sync_pct > 100) g_sync_pct = 100;
    int fill = (bw * g_sync_pct) / 100;
    if (fill > 0) g_scene->DrawRectangle(bx, by, fill, bh, COL_ACCENT);
    g_scene->DrawRectangle(bx, by, bw, 1, COL_BORDER);

    char pct[32];
    snprintf(pct, sizeof(pct), "%d%%", g_sync_pct);
    g_scene->DrawText(pct, g_fontH2, bx, by + 100, COL_ACCENT2);
    draw_wrapped(T(K_SYNC_NOTE), g_fontSmall, bx, by + 220, bw, COL_MUTED, 2);
}

static void draw_ui(void)
{
    draw_header();
    switch (g_screen) {
    case SCR_DASHBOARD: draw_dashboard(); break;
    case SCR_INFO: draw_info(); break;
    case SCR_PKG_CATALOGS: draw_pkg_catalogs(); break;
    case SCR_PKG_LIST: draw_pkg_list(); break;
    case SCR_PKG_DETAIL: draw_pkg_detail(); break;
    case SCR_PKG_JSON: draw_pkg_json(); break;
    case SCR_CAT_MGR: draw_cat_mgr(); break;
    case SCR_SOURCES: draw_sources(); break;
    case SCR_JSON_EXAMPLE: draw_example_json(); break;
    case SCR_INPUT: draw_input(); break;
    case SCR_RESULT: draw_result(); break;
    case SCR_SYNCING: draw_syncing(); break;
    default: draw_dashboard(); break;
    }
    draw_footer();
}

static void draw_background(void)
{
    const Color top = { 10, 21, 38 };
    const Color bot = { 12, 23, 41 };
    const int bands = 8;
    const int bh = FRAME_HEIGHT / bands;
    for (int i = 0; i < bands; ++i) {
        int t = (i * 255) / (bands - 1);
        Color c = {
            (uint8_t)(top.r + ((bot.r - top.r) * t) / 255),
            (uint8_t)(top.g + ((bot.g - top.g) * t) / 255),
            (uint8_t)(top.b + ((bot.b - top.b) * t) / 255)
        };
        g_scene->DrawRectangle(0, i * bh, FRAME_WIDTH, bh + 1, c);
    }
}

static void render_now(void)
{
    if (!g_scene) return;
    uint64_t t0 = ui_now_ms();
    draw_background();
    draw_ui();
    uint64_t t1 = ui_now_ms();
    g_scene->SubmitFlip(g_frameID);
    g_scene->FrameWait(g_frameID);
    g_scene->FrameBufferSwap();
    g_frameID++;
    g_dirty = false;
    uint64_t t2 = ui_now_ms();
    uint64_t draw_ms = t1 - t0;
    uint64_t total_ms = t2 - t0;
    g_frames++;
    if (g_frames == 1) {
        g_worst_ms = total_ms;
        g_worst_draw_ms = draw_ms;
        sscu_log("INFO", "ui_frame_ms first=1 total_ms=%llu draw_ms=%llu",
                 (unsigned long long)total_ms, (unsigned long long)draw_ms);
    } else if (total_ms > g_worst_ms || draw_ms > g_worst_draw_ms) {
        if (total_ms > g_worst_ms) g_worst_ms = total_ms;
        if (draw_ms > g_worst_draw_ms) g_worst_draw_ms = draw_ms;
        sscu_log("INFO",
                 "ui_frame_ms frame=%llu total_ms=%llu draw_ms=%llu worst_ms=%llu worst_draw_ms=%llu",
                 (unsigned long long)g_frames, (unsigned long long)total_ms,
                 (unsigned long long)draw_ms, (unsigned long long)g_worst_ms,
                 (unsigned long long)g_worst_draw_ms);
    }
}

/* ------------------------------------------------------------------ */
/* Sync v2 UI callbacks                                                */
/* ------------------------------------------------------------------ */

static void on_sync_progress(const char *message, int percent)
{
    int stage = 0;
    if (percent < 8) stage = 0;
    else if (percent < 46) stage = 1;
    else if (percent < 60) stage = 2;
    else if (percent < 72) stage = 3;
    else if (percent < 98) stage = 4;
    else stage = 5;
    const Key stageKeys[] = { K_STAGE_NET, K_STAGE_CAT, K_STAGE_CUSTOM,
                              K_STAGE_CHECKS, K_STAGE_APP, K_STAGE_FINAL };
    if (message && message[0]) snprintf(g_sync_msg, sizeof(g_sync_msg), "%s", message);
    g_sync_pct = percent;
    g_sync_stage = stage;
    snprintf(g_sync_stage_msg, sizeof(g_sync_stage_msg), "%s", T(stageKeys[stage]));
    g_screen = SCR_SYNCING;
    render_now();
}

static void start_sync(void)
{
    g_screen = SCR_SYNCING;
    snprintf(g_sync_msg, sizeof(g_sync_msg), "%s", T(K_SYNC_MSG));
    g_sync_stage = 0;
    snprintf(g_sync_stage_msg, sizeof(g_sync_stage_msg), "%s", T(K_STAGE_NET));
    g_sync_pct = 0;
    set_status(T(K_WORKING));
    render_now();

    SscuSyncResult res;
    sscu_run_sync(&res);
    g_last_result = res;
    g_has_result = true;
    snprintf(g_base_url, sizeof(g_base_url), "%s", res.base_url);
    snprintf(g_mirror_url, sizeof(g_mirror_url), "%s", res.mirror_url);
    snprintf(g_config_source, sizeof(g_config_source), "%s", res.config_source);
    snprintf(g_bootstrap_source, sizeof(g_bootstrap_source), "%s",
             res.bootstrap_source);
    sscu_bootstrap_source_info(g_config_source, g_bootstrap_source,
                               g_bootstrap_type, sizeof(g_bootstrap_type),
                               g_bootstrap_target, sizeof(g_bootstrap_target));
    load_catalog_times_ui();

    char st[240];
    snprintf(st, sizeof(st), T(K_FMT_DONE), res.ok, res.fail);
    set_status(st);
    g_screen = SCR_RESULT;
    render_now();
}

static void clamp_scroll(int *scroll, int count, int visible)
{
    int maxScroll = count > visible ? count - visible : 0;
    if (*scroll < 0) *scroll = 0;
    if (*scroll > maxScroll) *scroll = maxScroll;
}

/* ------------------------------------------------------------------ */
/* Input handling                                                      */
/* ------------------------------------------------------------------ */

static void switch_tab(int tab)
{
    cat_mgr_hold_reset();
    tab = ((tab % 4) + 4) % 4;
    g_menu_sel = tab;
    switch (tab) {
    case 0:
        g_screen = SCR_DASHBOARD;
        refresh_config_summary();
        set_status(T(K_READY));
        g_dirty = true;
        break;
    case 1:
        open_packages_root();
        break;
    case 2:
        open_catalogs();
        break;
    case 3:
        open_info();
        break;
    }
}

static void handle_input(void)
{
    const uint32_t UP = ORBIS_PAD_BUTTON_UP;
    const uint32_t DOWN = ORBIS_PAD_BUTTON_DOWN;
    const uint32_t LEFT = ORBIS_PAD_BUTTON_LEFT;
    const uint32_t RIGHT = ORBIS_PAD_BUTTON_RIGHT;
    const uint32_t CROSS = ORBIS_PAD_BUTTON_CROSS;
    const uint32_t CIRCLE = ORBIS_PAD_BUTTON_CIRCLE;
    const uint32_t SQUARE = ORBIS_PAD_BUTTON_SQUARE;
    const uint32_t TRIANGLE = ORBIS_PAD_BUTTON_TRIANGLE;
    const uint32_t L1 = ORBIS_PAD_BUTTON_L1;
    const uint32_t R1 = ORBIS_PAD_BUTTON_R1;

    /* L1/R1 always switch tabs, from anywhere. */
    if (g_ctrl.Pressed(L1) || g_ctrl.Pressed(R1)) {
        int cur = tab_for_screen();
        int dir = g_ctrl.Pressed(L1) ? -1 : 1;
        switch_tab(cur + dir);
        return;
    }

    switch (g_screen) {
    case SCR_DASHBOARD:
        if (g_ctrl.Pressed(CROSS)) start_sync();
        break;

    case SCR_INFO:
        if (g_ctrl.Repeat(UP)) {
            g_info_scroll--;
            info_clamp_scroll();
            g_dirty = true;
        }
        if (g_ctrl.Repeat(DOWN)) {
            g_info_scroll++;
            info_clamp_scroll();
            g_dirty = true;
        }
        if (g_ctrl.Pressed(LEFT) || g_ctrl.Pressed(RIGHT)) {
            int dir = g_ctrl.Pressed(LEFT) ? -1 : 1;
            set_language_and_save((g_lang + dir + L_COUNT) % L_COUNT);
            info_clamp_scroll();
        }
        if (g_ctrl.Pressed(CROSS)) {
            open_edit_source();
        }
        if (g_ctrl.Pressed(TRIANGLE)) {
            sscu_clear_config_override();
            sscu_log("INFO", "update source override reset");
            refresh_config_summary();
            info_clamp_scroll();
            set_status(T(K_RESET_DONE));
            g_dirty = true;
        }
        if (g_ctrl.Pressed(SQUARE)) {
            memset(&g_checks_res, 0, sizeof(g_checks_res));
            sscu_run_checks(&g_checks_res);
            load_log_tail();
            info_clamp_scroll();
            set_status(T(K_REFRESH));
            g_dirty = true;
        }
        break;

    case SCR_SOURCES: {
        int count = (int)g_sources.size();
        if (g_ctrl.Repeat(UP)) {
            g_sources_sel--;
            if (g_sources_sel < 0) g_sources_sel = 0;
            g_dirty = true;
        }
        if (g_ctrl.Repeat(DOWN)) {
            g_sources_sel++;
            if (g_sources_sel >= count) g_sources_sel = count > 0 ? count - 1 : 0;
            g_dirty = true;
        }
        if (g_ctrl.Pressed(SQUARE)) {
            open_input_keyboard();
        } else if (g_ctrl.Pressed(TRIANGLE)) {
            delete_selected_source();
        } else if (g_ctrl.Pressed(CROSS)) {
            open_example_json();
        } else if (g_ctrl.Pressed(CIRCLE)) {
            open_catalogs();
        }
        break;
    }

    case SCR_JSON_EXAMPLE: {
        int total = (int)g_example_lines.size();
        int visible = (CH - 36) / 25;
        if (g_ctrl.Repeat(UP)) { g_example_scroll--; clamp_scroll(&g_example_scroll, total, visible); g_dirty = true; }
        if (g_ctrl.Repeat(DOWN)) { g_example_scroll++; clamp_scroll(&g_example_scroll, total, visible); g_dirty = true; }
        if (g_ctrl.Pressed(CIRCLE)) {
            load_sources_ui();
            g_screen = SCR_SOURCES;
            set_status(T(K_SOURCES));
            g_dirty = true;
        }
        break;
    }

    case SCR_INPUT: {
        std::vector<KeyRowDef> rows;
        kb_rows(rows);
        int nr = (int)rows.size();
        if (g_kb_row < 0) g_kb_row = 0;
        if (g_kb_row >= nr) g_kb_row = nr - 1;
        if (g_kb_col < 0) g_kb_col = 0;
        if (g_kb_col >= rows[g_kb_row].count) g_kb_col = rows[g_kb_row].count - 1;
        bool moved = false;
        if (g_ctrl.Repeat(UP)) { if (g_kb_row > 0) g_kb_row--; moved = true; }
        if (g_ctrl.Repeat(DOWN)) { if (g_kb_row < nr - 1) g_kb_row++; moved = true; }
        if (g_ctrl.Repeat(LEFT)) { if (g_kb_col > 0) g_kb_col--; moved = true; }
        if (g_ctrl.Repeat(RIGHT)) { if (g_kb_col < rows[g_kb_row].count - 1) g_kb_col++; moved = true; }
        if (moved) {
            if (g_kb_col >= rows[g_kb_row].count) g_kb_col = rows[g_kb_row].count - 1;
            g_dirty = true;
        }
        if (g_ctrl.Pressed(CROSS)) {
            handle_kb_key(rows[g_kb_row].keys[g_kb_col]);
            g_dirty = true;
        } else if (g_ctrl.Pressed(CIRCLE)) {
            if (g_kb_mode == 0) load_sources_ui();
            g_screen = g_kb_mode == 1 ? SCR_INFO : SCR_SOURCES;
            set_status(g_kb_mode == 1 ? T(K_NAV_INFO) : T(K_SOURCES));
            g_kb_mode = 0;
            g_dirty = true;
        }
        break;
    }

    case SCR_PKG_CATALOGS: {
        int catN = (int)g_pkg_idx.catalogs.size();
        int rows = catN + 1;
        if (g_pkg_cat_sel < 0) g_pkg_cat_sel = 0;
        if (g_pkg_cat_sel >= rows) g_pkg_cat_sel = rows - 1;
        if (g_ctrl.Repeat(UP)) { if (g_pkg_cat_sel > 0) g_pkg_cat_sel--; g_dirty = true; }
        if (g_ctrl.Repeat(DOWN)) { if (g_pkg_cat_sel < rows - 1) g_pkg_cat_sel++; g_dirty = true; }
        if (g_ctrl.Pressed(CROSS)) {
            if (g_pkg_idx.catalogs.empty()) {
                packages_rescan();
            } else if (g_pkg_cat_sel == 0) {
                open_package_list(-1);
            } else {
                open_package_list(g_pkg_cat_sel - 1);
            }
        } else if (g_ctrl.Pressed(SQUARE)) {
            packages_rescan();
        }
        break;
    }

    case SCR_CAT_MGR: {
        int total = (int)g_mgr_active.size() + (int)g_mgr_disabled.size();
        bool selection_moved = false;
        if (total > 0) {
            if (g_ctrl.Repeat(UP)) {
                if (g_mgr_sel > 0) {
                    g_mgr_sel--;
                    selection_moved = true;
                }
                cat_mgr_clamp();
                g_dirty = true;
            }
            if (g_ctrl.Repeat(DOWN)) {
                if (g_mgr_sel < total - 1) {
                    g_mgr_sel++;
                    selection_moved = true;
                }
                cat_mgr_clamp();
                g_dirty = true;
            }
        }
        if (selection_moved) cat_mgr_hold_reset();
        bool valid_sel = (g_mgr_sel >= 0 && g_mgr_sel < total);
        bool tri_down = g_ctrl.Held(TRIANGLE);
        bool tri_pressed = g_ctrl.Pressed(TRIANGLE);
        uint64_t now = ui_now_ms();
        bool consumed = false;
        if (g_mgr_hold_active) {
            if (!valid_sel || g_mgr_hold_idx != g_mgr_sel) {
                cat_mgr_hold_reset();
                g_dirty = true;
            } else if (!tri_down) {
                cat_mgr_hold_reset();
                set_status(T(K_HOLD_REMOVE_HINT));
                g_dirty = true;
            } else {
                uint64_t elapsed =
                    now >= g_mgr_hold_start_ms ? now - g_mgr_hold_start_ms : 0;
                g_mgr_hold_progress =
                    elapsed >= MGR_REMOVE_HOLD_MS
                        ? 1.0f
                        : (float)elapsed / (float)MGR_REMOVE_HOLD_MS;
                g_dirty = true;
                if (elapsed >= MGR_REMOVE_HOLD_MS) {
                    cat_mgr_hold_reset();
                    cat_mgr_remove_selected();
                    consumed = true;
                }
            }
        }
        if (!consumed && !g_mgr_hold_active && !selection_moved &&
            tri_pressed && valid_sel) {
            g_mgr_hold_active = true;
            g_mgr_hold_idx = g_mgr_sel;
            g_mgr_hold_start_ms = now;
            g_mgr_hold_progress = 0.0f;
            set_status(T(K_HOLD_REMOVE_HINT));
            g_dirty = true;
        }
        if (!consumed) {
            if (g_ctrl.Pressed(SQUARE)) {
                cat_mgr_hold_reset();
                open_sources();
            } else if (g_ctrl.Pressed(CROSS)) {
                cat_mgr_hold_reset();
                if (g_mgr_sel >= 0 && g_mgr_sel < (int)g_mgr_active.size())
                    cat_mgr_disable_selected();
                else
                    cat_mgr_activate_selected();
            }
        }
        break;
    }

    case SCR_PKG_LIST: {
        int count = (int)g_pkg_visible.size();
        if (count > 0) {
            if (g_ctrl.Repeat(UP)) {
                if (g_pkg_sel > 0) g_pkg_sel--;
                if (g_pkg_sel < g_pkg_scroll) g_pkg_scroll = g_pkg_sel;
                g_dirty = true;
            }
            if (g_ctrl.Repeat(DOWN)) {
                if (g_pkg_sel < count - 1) g_pkg_sel++;
                if (g_pkg_sel >= g_pkg_scroll + PKG_VISIBLE)
                    g_pkg_scroll = g_pkg_sel - PKG_VISIBLE + 1;
                g_dirty = true;
            }
            if (g_ctrl.Pressed(CROSS)) {
                open_package_detail(g_pkg_visible[g_pkg_sel]);
            }
        }
        if (g_ctrl.Pressed(SQUARE)) {
            packages_rescan();
            rebuild_pkg_visible();
        } else if (g_ctrl.Pressed(CIRCLE)) {
            g_screen = SCR_PKG_CATALOGS;
            g_dirty = true;
        }
        break;
    }

    case SCR_PKG_DETAIL: {
        int visible = (CH - 40) / (g_scene->LineHeight(g_fontSmall) + 10);
        int total = (int)g_detail_lines.size();
        if (g_ctrl.Repeat(UP)) { g_detail_scroll--; clamp_scroll(&g_detail_scroll, total, visible); g_dirty = true; }
        if (g_ctrl.Repeat(DOWN)) { g_detail_scroll++; clamp_scroll(&g_detail_scroll, total, visible); g_dirty = true; }
        if (g_ctrl.Pressed(CROSS) || g_ctrl.Pressed(SQUARE)) {
            open_pkg_json();
        } else if (g_ctrl.Pressed(CIRCLE)) {
            g_screen = SCR_PKG_LIST;
            g_dirty = true;
        }
        break;
    }

    case SCR_PKG_JSON: {
        int visible = (CH - 36) / 25;
        int total = (int)g_pkg_json_lines.size();
        if (g_ctrl.Repeat(UP)) { g_pkg_json_scroll--; clamp_scroll(&g_pkg_json_scroll, total, visible); g_dirty = true; }
        if (g_ctrl.Repeat(DOWN)) { g_pkg_json_scroll++; clamp_scroll(&g_pkg_json_scroll, total, visible); g_dirty = true; }
        if (g_ctrl.Pressed(CIRCLE)) {
            g_screen = SCR_PKG_DETAIL;
            set_status(T(K_DETAILS));
            g_dirty = true;
        }
        break;
    }

    case SCR_RESULT:
        if (g_ctrl.Pressed(CIRCLE) || g_ctrl.Pressed(CROSS)) {
            g_screen = SCR_DASHBOARD;
            switch_tab(0);
        }
        break;

    default:
        break;
    }
}

/* ------------------------------------------------------------------ */
/* Native dialog fallback                                              */
/* ------------------------------------------------------------------ */

static inline void set_magic_number(uint32_t *magic,
                                    const OrbisCommonDialogBaseParam *param)
{
    *magic = (uint32_t)(ORBIS_COMMON_DIALOG_MAGIC_NUMBER + (uint64_t)param);
}

static inline void base_param_init(OrbisCommonDialogBaseParam *param)
{
    memset(param, 0x0, sizeof(OrbisCommonDialogBaseParam));
    param->size = (uint32_t)sizeof(OrbisCommonDialogBaseParam);
    set_magic_number(&(param->magic), param);
}

static inline void msg_dialog_param_init(OrbisMsgDialogParam *param)
{
    memset(param, 0x0, sizeof(OrbisMsgDialogParam));
    base_param_init(&param->baseParam);
    param->size = sizeof(OrbisMsgDialogParam);
}

static int dialog_init_native(void)
{
    if (sceSysmoduleLoadModule(ORBIS_SYSMODULE_MESSAGE_DIALOG) < 0) return 0;
    if (sceCommonDialogInitialize() < 0) return 0;
    return 1;
}

static int show_message_native(const char *msg)
{
    OrbisMsgDialogParam param;
    OrbisMsgDialogUserMessageParam user_msg_param;
    OrbisMsgDialogResult result;
    if (sceMsgDialogInitialize() < 0) return -1;
    msg_dialog_param_init(&param);
    param.mode = ORBIS_MSG_DIALOG_MODE_USER_MSG;
    memset(&user_msg_param, 0, sizeof(user_msg_param));
    user_msg_param.msg = msg;
    user_msg_param.buttonType = ORBIS_MSG_DIALOG_BUTTON_TYPE_OK;
    param.userMsgParam = &user_msg_param;
    if (sceMsgDialogOpen(&param) < 0) {
        sceMsgDialogTerminate();
        return -1;
    }
    OrbisCommonDialogStatus status;
    do {
        sceKernelUsleep(50000);
        status = sceMsgDialogUpdateStatus();
    } while (status != ORBIS_COMMON_DIALOG_STATUS_FINISHED &&
             (int32_t)status >= 0);
    int confirmed = 0;
    if (status == ORBIS_COMMON_DIALOG_STATUS_FINISHED) {
        sceMsgDialogClose();
        memset(&result, 0, sizeof(result));
        if (sceMsgDialogGetResult(&result) >= 0) {
            confirmed = (result.buttonId == ORBIS_MSG_DIALOG_BUTTON_ID_OK ||
                         result.buttonId == ORBIS_MSG_DIALOG_BUTTON_ID_YES);
        } else {
            confirmed = -1;
        }
    } else {
        confirmed = -1;
    }
    sceMsgDialogTerminate();
    return confirmed;
}

static int run_dialog_fallback(void)
{
    int dlg_ready = dialog_init_native();
    sscu_set_ui_context("dialogs", dlg_ready);
    sscu_set_progress_cb(NULL);
    sscu_log(dlg_ready ? "INFO" : "WARN",
             "ui fallback=dialogs dialog_init=%d language=%s", dlg_ready,
             LANG_CODES[g_lang]);
    if (dlg_ready) {
        char msg[1024];
        snprintf(msg, sizeof(msg), T(K_DIALOG_FIRST), SSCU_VERSION);
        int confirm = show_message_native(msg);
        sscu_log("INFO", "first dialog confirm=%d", confirm);
        if (confirm == 0) {
            for (;;) sceKernelUsleep(1000000);
        }
    }
    SscuSyncResult res;
    sscu_run_sync(&res);
    if (dlg_ready) {
        char lines[600];
        size_t off = 0;
        lines[0] = 0;
        for (int i = 0; i < res.catalog_count && i < 4; ++i) {
            char one[220];
            std::string label = res.catalogs[i].name;
            snprintf(one, sizeof(one), "- %.72s: %s\n", label.c_str(),
                     file_status_label(res.catalogs[i].status));
            size_t len = strlen(one);
            if (off + len >= sizeof(lines)) break;
            memcpy(lines + off, one, len + 1);
            off += len;
        }
        std::string app = app_state_line(&res);
        char msg[1600];
        snprintf(msg, sizeof(msg), T(K_DIALOG_RESULT), lines, app.c_str());
        show_message_native(msg);
    }
    for (;;) sceKernelUsleep(1000000);
    return 0;
}

/* ------------------------------------------------------------------ */
/* Init / main                                                         */
/* ------------------------------------------------------------------ */

static bool gui_init(void)
{
    g_scene = new Scene2D(FRAME_WIDTH, FRAME_HEIGHT, 4);
    if (!g_scene) return false;
    if (!g_scene->Init(0xC000000, 2)) {
        sscu_log("ERROR", "gui init: Scene2D Init failed");
        return false;
    }
    if (!g_scene->InitFont(&g_fontHeadline, FONT_PATH, 56) ||
        !g_scene->InitFont(&g_fontTitle, FONT_PATH, 44) ||
        !g_scene->InitFont(&g_fontH2, FONT_PATH, 34) ||
        !g_scene->InitFont(&g_fontNav, FONT_PATH, 32) ||
        !g_scene->InitFont(&g_fontBody, FONT_PATH, 26) ||
        !g_scene->InitFont(&g_fontSmall, FONT_PATH, 21) ||
        !g_scene->InitFont(&g_fontLog, FONT_PATH, 20) ||
        !g_scene->InitFont(&g_fontTiny, FONT_PATH, 20)) {
        sscu_log("ERROR", "gui init: font load failed path=%s", FONT_PATH);
        return false;
    }
    if (!g_ctrl.Init(-1)) {
        sscu_log("ERROR", "gui init: controller Init failed");
        return false;
    }
    return true;
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    sscu_ensure_dirs();
    sscu_cleanup_legacy_catalogs();
    detect_secret_stash_meta();
    sscu_set_ui_context("gui", 0);
    sscu_set_progress_cb(NULL);
    sscu_log("INFO", "app start version=%s title_id=%s ui=gui", SSCU_VERSION,
             SSCU_TITLE_ID);

    char lang[8];
    sscu_load_language(lang, sizeof(lang));
    int lang_idx = L_EN;
    for (int i = 0; i < L_COUNT; ++i)
        if (strcmp(lang, LANG_CODES[i]) == 0) lang_idx = i;
    tr_set_language(lang_idx);
    sscu_log("INFO", "ui language=%s (%d)", LANG_CODES[g_lang], g_lang);

    if (!gui_init()) {
        sscu_log("WARN", "gui init failed, falling back to native dialogs");
        return run_dialog_fallback();
    }

    refresh_config_summary();
    sscu_set_progress_cb(on_sync_progress);
    phone_server_start();

    g_screen = SCR_DASHBOARD;
    g_menu_sel = 0;
    set_status(T(K_READY));
    render_now();

    for (;;) {
        g_ctrl.Poll();
        handle_input();
        char added_link[256];
        int poll_res = phone_server_poll(added_link, sizeof(added_link));
        if (poll_res == 1) {
            if (g_screen == SCR_SOURCES) {
                load_sources_ui();
                g_sources_sel = (int)g_sources.size() - 1;
            } else if (g_screen == SCR_JSON_EXAMPLE ||
                       (g_screen == SCR_INPUT && g_kb_mode == 0)) {
                load_sources_ui();
            }
            set_status(T(K_PHONE_ADDED));
            g_dirty = true;
        } else if (poll_res == 3) {
            if (g_screen == SCR_CAT_MGR) {
                reload_cat_mgr();
            } else if (g_screen == SCR_PKG_CATALOGS || g_screen == SCR_PKG_LIST ||
                g_screen == SCR_PKG_DETAIL || g_screen == SCR_PKG_JSON) {
                packages_scan(g_pkg_idx);
                g_pkg_loaded = true;
                if (g_screen == SCR_PKG_LIST) {
                    rebuild_pkg_visible();
                } else if (g_screen != SCR_PKG_CATALOGS) {
                    g_screen = SCR_PKG_CATALOGS;
                    g_pkg_cat_sel = 0;
                } else {
                    int rows = 1 + (int)g_pkg_idx.catalogs.size();
                    if (g_pkg_cat_sel >= rows) g_pkg_cat_sel = rows - 1;
                }
            }
            set_status(T(K_JSON_ADDED));
            g_dirty = true;
        } else if (poll_res == 2) {
            g_dirty = true;
        }
        if (g_dirty && g_screen != SCR_SYNCING) render_now();
        sceKernelUsleep(10000);
    }
    return 0;
}
