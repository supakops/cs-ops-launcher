// SPDX-License-Identifier: MIT
// Copyright (c) 2026 supakops (CS:OPS project)
/*
 Counter-Strike: ONE POINT SIX (CS:OPS) launcher (CSOPS.exe) - Windows, C, no dependency.

 - installs the game: copies the player's Steam Half-Life (with Counter-Strike)
   into "game\" next to the launcher (the Steam folder is never modified);
 - keeps the client files up to date from a manifest (HTTP(S) URL, e.g. a raw
   file of a public Git repository, or a local folder for an offline pack):
     cstest-manifest 1
     version <name>
     base <url or path, relative to the manifest>   (game files)
     launcher <sha256> <size> <path relative to the manifest>
     file <sha256> <size> <path relative to game\ and to base>
     note <text>                                       (release notes, UTF-8)
   every file is checked with SHA-256 before it replaces the old one;
 - updates itself (CSOPS.exe) the same way;
 - starts Steam if needed, the Steam broker and the game;
 - "Logs": zips the logs on the desktop for bug reports;
 - "Rules": ranked rules of the beta.

 Config: launcher.cfg next to the exe:  update_url=<manifest url or path>

 Build: ./build.sh (MinGW-w64), or x86_64-w64-mingw32-gcc -O2 -municode -mwindows -static -o CSOPS.exe launcher.c launcher.res -lwinhttp -lshell32 -lole32 -lgdi32 -lcomctl32 -lmsimg32
*/
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>
#include <shlobj.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <stdarg.h>

#define LAUNCHER_VERSION L"1.6.3"
#define DISCORD_URL L"https://discord.gg/crHBr2Bgfw"
#define DEFAULT_UPDATE_URL L"https://raw.githubusercontent.com/supakops/cs-ops/main/release/manifest.txt"
#define MAX_FILES 2048

/* ======================================================================= */
/* SHA-256                                                                 */
/* ======================================================================= */
typedef struct { uint32_t h[8]; uint64_t len; uint8_t buf[64]; size_t n; } sha256_t;

static const uint32_t K256[64] = {
	0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
	0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
	0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
	0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
	0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
	0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
	0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
	0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };

#define ROR32( x, n ) ((( x ) >> ( n )) | (( x ) << ( 32 - ( n ))))

static void sha_block( sha256_t *c, const uint8_t *p )
{
	uint32_t w[64], a, b, d, e, f, g, h, cc;
	for( int i = 0; i < 16; i++ )
		w[i] = (uint32_t)p[i*4] << 24 | (uint32_t)p[i*4+1] << 16 | (uint32_t)p[i*4+2] << 8 | p[i*4+3];
	for( int i = 16; i < 64; i++ )
	{
		uint32_t s0 = ROR32( w[i-15], 7 ) ^ ROR32( w[i-15], 18 ) ^ ( w[i-15] >> 3 );
		uint32_t s1 = ROR32( w[i-2], 17 ) ^ ROR32( w[i-2], 19 ) ^ ( w[i-2] >> 10 );
		w[i] = w[i-16] + s0 + w[i-7] + s1;
	}
	a = c->h[0]; b = c->h[1]; cc = c->h[2]; d = c->h[3]; e = c->h[4]; f = c->h[5]; g = c->h[6]; h = c->h[7];
	for( int i = 0; i < 64; i++ )
	{
		uint32_t t1 = h + ( ROR32( e, 6 ) ^ ROR32( e, 11 ) ^ ROR32( e, 25 )) + (( e & f ) ^ ( ~e & g )) + K256[i] + w[i];
		uint32_t t2 = ( ROR32( a, 2 ) ^ ROR32( a, 13 ) ^ ROR32( a, 22 )) + (( a & b ) ^ ( a & cc ) ^ ( b & cc ));
		h = g; g = f; f = e; e = d + t1; d = cc; cc = b; b = a; a = t1 + t2;
	}
	c->h[0] += a; c->h[1] += b; c->h[2] += cc; c->h[3] += d; c->h[4] += e; c->h[5] += f; c->h[6] += g; c->h[7] += h;
}

static void sha_init( sha256_t *c )
{
	static const uint32_t iv[8] = { 0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19 };
	memcpy( c->h, iv, sizeof( iv ));
	c->len = 0; c->n = 0;
}

static void sha_update( sha256_t *c, const void *data, size_t len )
{
	const uint8_t *p = data;
	c->len += len;
	while( len )
	{
		size_t k = 64 - c->n;
		if( k > len ) k = len;
		memcpy( c->buf + c->n, p, k );
		c->n += k; p += k; len -= k;
		if( c->n == 64 ) { sha_block( c, c->buf ); c->n = 0; }
	}
}

static void sha_final_hex( sha256_t *c, char out[65] )
{
	uint64_t bits = c->len * 8;
	uint8_t pad = 0x80, zero = 0, lenb[8];
	sha_update( c, &pad, 1 );
	while( c->n != 56 ) sha_update( c, &zero, 1 );
	for( int i = 0; i < 8; i++ ) lenb[i] = (uint8_t)( bits >> ( 56 - i * 8 ));
	sha_update( c, lenb, 8 );
	for( int i = 0; i < 8; i++ )
		sprintf( out + i * 8, "%08x", c->h[i] );
	out[64] = 0;
}

static void sha_hex( const void *data, size_t len, char out[65] )
{
	sha256_t c;
	sha_init( &c );
	sha_update( &c, data, len );
	sha_final_hex( &c, out );
}

/* ======================================================================= */
/* globals, log, helpers                                                   */
/* ======================================================================= */
static wchar_t g_root[MAX_PATH];  /* folder of CSTest.exe */
static wchar_t g_game[MAX_PATH];  /* g_root\game */
static wchar_t g_self[MAX_PATH];  /* CSTest.exe */
static HWND    g_wnd;

typedef enum { ST_BUSY, ST_READY, ST_NEED_HL, ST_ERROR } lstate_t;

static struct
{
	CRITICAL_SECTION cs;
	lstate_t state;
	wchar_t status[300];
	wchar_t detail[300];
	int progress;            /* 0..1000, -1 = hidden */
	wchar_t version[80];     /* installed client version */
	wchar_t notes[6000];     /* release notes */
	int playable;            /* xash3d.exe present */
} ui;

#define WM_APP_REFRESH ( WM_APP + 1 )

/* ======================================================================= */
/* language (English by default, French chosen with the flags at the top)  */
/* ======================================================================= */
static int g_fr; /* 1 = French: launcher texts and the game (-language french) */

/* Smart App Control (Windows 11) blocks programs it does not know yet: the game files are not signed */
#define SAC_TEXT_EN L"Windows did not let the game start: Smart App Control, a Windows 11 protection, blocks programs it does not know yet, and the CS:OPS game files are not signed yet.\r\n\r\n" \
	L"To play, choose Off in the Smart App Control settings, then click PLAY again. Windows has no exception list for it: it is on or off for every program.\r\n\r\n" \
	L"On an up-to-date Windows 11 (April 2026 update or later) you can turn it back on there at any time. On older versions, turning it off is permanent unless Windows is reset.\r\n\r\n" \
	L"Open the Smart App Control settings now?"
#define SAC_TEXT_FR L"Windows n'a pas laissé le jeu démarrer : Smart App Control, une protection de Windows 11, bloque les programmes qu'il ne connaît pas encore, et les fichiers du jeu CS:OPS ne sont pas encore signés.\r\n\r\n" \
	L"Pour jouer, choisissez Désactivé dans les paramètres de Smart App Control, puis cliquez à nouveau sur JOUER. Windows ne propose pas de liste d'exceptions : la protection est active ou non pour tous les programmes.\r\n\r\n" \
	L"Avec Windows 11 à jour (mise à jour d'avril 2026 ou plus récente), vous pourrez la réactiver au même endroit à tout moment. Sur les versions plus anciennes, la désactivation est définitive, sauf en réinitialisant Windows.\r\n\r\n" \
	L"Ouvrir les paramètres de Smart App Control maintenant ?"

static const wchar_t *const LANG_FR[][2] = {
	{ L"PLAY", L"JOUER" },
	{ L"Join our Discord", L"Rejoindre notre Discord" },
	{ L"Rules", L"Règles" },
	{ L"Bug report logs", L"Logs pour signaler un bug" },
	{ L"Game folder", L"Dossier du jeu" },
	{ L"Clean downloaded content", L"Nettoyer les téléchargements" },
	{ L"Check for updates", L"Rechercher des mises à jour" },
	{ L"SELECT HALF-LIFE", L"CHOISIR HALF-LIFE" },
	{ L"PLEASE WAIT...", L"PATIENTEZ..." },
	{ L"WHAT'S NEW", L"NOUVEAUTÉS" },
	{ L"Release notes will show up here after the first update.", L"Les notes de version s'afficheront ici après la première mise à jour." },
	{ L"Starting...", L"Démarrage..." },
	{ L"Steam Half-Life not found.", L"Half-Life (Steam) introuvable." },
	{ L"Select your Steam Half-Life folder (Steam > Half-Life > Manage > Browse local files).", L"Choisissez votre dossier Half-Life de Steam (Steam > Half-Life > Gérer > Parcourir les fichiers locaux)." },
	{ L"Installing: copying your Steam Half-Life...", L"Installation : copie de votre Half-Life Steam..." },
	{ L"Your Steam folder is not modified.", L"Votre dossier Steam n'est pas modifié." },
	{ L"%d file(s) could not be copied (see launcher.log). Close Steam or the game and try again.", L"%d fichier(s) n'ont pas pu être copiés (voir launcher.log). Fermez Steam ou le jeu et réessayez." },
	{ L"The copy failed.", L"La copie a échoué." },
	{ L"%lld / %lld files", L"%lld / %lld fichiers" },
	{ L"Checking for updates...", L"Recherche de mises à jour..." },
	{ L"Could not check for updates.", L"Impossible de vérifier les mises à jour." },
	{ L"Updating the launcher...", L"Mise à jour du launcher..." },
	{ L"Checking files...", L"Vérification des fichiers..." },
	{ L"An update is available: close the game.", L"Une mise à jour est disponible : fermez le jeu." },
	{ L"Then click \"Check for updates\".", L"Puis cliquez sur « Rechercher des mises à jour »." },
	{ L"Updating to %ls...", L"Mise à jour vers %ls..." },
	{ L"The update failed.", L"La mise à jour a échoué." },
	{ L"Ready to play  -  version %ls", L"Prêt à jouer  -  version %ls" },
	{ L"%ls. Check your connection / antivirus, then click \"Check for updates\".", L"%ls. Vérifiez votre connexion / antivirus, puis cliquez sur « Rechercher des mises à jour »." },
	{ L"Could not download the game files.", L"Impossible de télécharger les fichiers du jeu." },
	{ L"Client files are missing.", L"Des fichiers du client manquent." },
	{ L"No update source provided the client (launcher.cfg).", L"Aucune source de mise à jour n'a fourni le client (launcher.cfg)." },
	{ L"The game is already running.", L"Le jeu est déjà lancé." },
	{ L"Could not start the game.", L"Impossible de lancer le jeu." },
	{ L"See launcher.log.", L"Voir launcher.log." },
	{ L"Windows blocked the game (Smart App Control).", L"Windows a bloqué le jeu (Smart App Control)." },
	{ L"Click PLAY again once it is allowed.", L"Cliquez à nouveau sur JOUER une fois autorisé." },
	{ L"Windows blocked the game", L"Windows a bloqué le jeu" },
	{ SAC_TEXT_EN, SAC_TEXT_FR },
	{ L"Starting the game...", L"Lancement du jeu..." },
	{ L"Logs saved to your desktop.", L"Logs enregistrés sur votre bureau." },
	{ L"Post the .zip in #bug-reports on our Discord (or a GitHub issue) and describe the problem.", L"Postez le .zip dans #bug-reports sur notre Discord (ou dans une issue GitHub) et décrivez le problème." },
	{ L"Could not create the file on the desktop.", L"Impossible de créer le fichier sur le bureau." },
	{ L"This folder does not contain Half-Life with Counter-Strike (valve and cstrike folders).", L"Ce dossier ne contient pas Half-Life avec Counter-Strike (dossiers valve et cstrike)." },
	{ L"Select your Steam Half-Life folder (it contains hl.exe, valve and cstrike)", L"Choisissez votre dossier Half-Life de Steam (il contient hl.exe, valve et cstrike)" },
	{ L"The game is not installed yet.", L"Le jeu n'est pas encore installé." },
	{ L"Close the game first, then try again.", L"Fermez d'abord le jeu, puis réessayez." },
	{ L"There is no downloaded content to clean.", L"Il n'y a aucun contenu téléchargé à nettoyer." },
	{ L"Delete %lld file(s) (%.1f MB) downloaded from community servers?\n\nMaps, models, sounds and sprays from servers you joined. They will be downloaded again when you join a server that uses them.",
	  L"Supprimer %lld fichier(s) (%.1f Mo) téléchargés depuis les serveurs communautaires ?\n\nCartes, modèles, sons et graffitis des serveurs rejoints. Ils seront retéléchargés si vous rejoignez un serveur qui les utilise." },
	{ L"CS:OPS installs the game next to CSOPS.exe, so it must be alone in an empty folder.\r\n\r\nThis folder already contains other files:\r\n%ls\r\n\r\nCreate an empty folder (for example C:\\Games\\CS-OPS), move CSOPS.exe into it, then start it from there.",
	  L"CS:OPS installe le jeu à côté de CSOPS.exe : il doit donc être seul dans un dossier vide.\r\n\r\nCe dossier contient déjà d'autres fichiers :\r\n%ls\r\n\r\nCréez un dossier vide (par exemple C:\\Jeux\\CS-OPS), déplacez-y CSOPS.exe, puis lancez-le depuis ce dossier." },
	{ L"Choose an empty folder", L"Choisissez un dossier vide" },
	{ L"Done, but %d item(s) could not be removed (in use or protected).", L"Terminé, mais %d élément(s) n'ont pas pu être supprimés (utilisés ou protégés)." },
	{ L"Done: %.1f MB freed.", L"Terminé : %.1f Mo libérés." },
	{ L"CS:OPS - Beta rules", L"CS:OPS - Règles de la bêta" },
	{ L"invalid address", L"adresse invalide" },
	{ L"the server answered %lu", L"le serveur a répondu %lu" },
	{ L"file too large", L"fichier trop volumineux" },
	{ L"no connection", L"pas de connexion" },
	{ L"server name not found (DNS, or the site is blocked)", L"serveur introuvable (DNS, ou site bloqué)" },
	{ L"connection timed out", L"délai de connexion dépassé" },
	{ L"connection refused or cut (firewall, antivirus or VPN)", L"connexion refusée ou coupée (pare-feu, antivirus ou VPN)" },
	{ L"secure connection failed (TLS 1.2 missing, antivirus HTTPS scanning, or wrong system date)", L"échec de la connexion sécurisée (TLS 1.2 absent, analyse HTTPS de l'antivirus, ou date système incorrecte)" },
	{ L"%ls (error %lu)", L"%ls (erreur %lu)" },
	{ L"file not found", L"fichier introuvable" },
	{ L"unreadable manifest", L"liste des fichiers illisible" },
	{ L"downloaded file is corrupted or not published yet (try again in a few minutes)", L"fichier téléchargé corrompu ou pas encore publié (réessayez dans quelques minutes)" },
	{ L"cannot write the file (permissions?)", L"impossible d'écrire le fichier (droits ?)" },
	{ L"disk full?", L"disque plein ?" },
	{ L"file in use by another program (close the game)", L"fichier utilisé par un autre programme (fermez le jeu)" },
	{ L"Language", L"Langue" },
};

/* the French text of an English one (exact match), or the English text */
static const wchar_t *T( const wchar_t *en )
{
	if( !g_fr || !en )
		return en;
	for( size_t i = 0; i < sizeof( LANG_FR ) / sizeof( LANG_FR[0] ); i++ )
		if( !wcscmp( LANG_FR[i][0], en ))
			return LANG_FR[i][1];
	return en;
}

/* the choice is kept next to CSOPS.exe (csops_settings.txt: language=french) */
static void LoadLanguage( void )
{
	wchar_t path[MAX_PATH];
	char line[128];
	FILE *f;
	swprintf( path, MAX_PATH, L"%ls\\csops_settings.txt", g_root );
	if( !( f = _wfopen( path, L"rb" )))
		return;
	while( fgets( line, sizeof( line ), f ))
		if( !strncmp( line, "language=", 9 ))
			g_fr = !strncmp( line + 9, "french", 6 );
	fclose( f );
}

static void SaveLanguage( void )
{
	wchar_t path[MAX_PATH];
	FILE *f;
	swprintf( path, MAX_PATH, L"%ls\\csops_settings.txt", g_root );
	if(( f = _wfopen( path, L"wb" )))
	{
		fprintf( f, "language=%s\r\n", g_fr ? "french" : "english" );
		fclose( f );
	}
}

#define WM_APP_RESTART ( WM_APP + 2 )

static void LogLine( const wchar_t *fmt, ... )
{
	wchar_t path[MAX_PATH], line[1024];
	va_list ap;
	SYSTEMTIME t;
	FILE *f;

	va_start( ap, fmt );
	_vsnwprintf( line, 1023, fmt, ap );
	line[1023] = 0;
	va_end( ap );
	swprintf( path, MAX_PATH, L"%ls\\launcher.log", g_root );
	if( !( f = _wfopen( path, L"ab" )))
		return;
	GetLocalTime( &t );
	char u8[3072];
	WideCharToMultiByte( CP_UTF8, 0, line, -1, u8, sizeof( u8 ), NULL, NULL );
	fprintf( f, "[%04d-%02d-%02d %02d:%02d:%02d] %s\r\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, u8 );
	fclose( f );
}

static void Refresh( void )
{
	if( g_wnd )
		PostMessageW( g_wnd, WM_APP_REFRESH, 0, 0 );
}

static void SetStatus( lstate_t st, int progress, const wchar_t *status, const wchar_t *detail )
{
	EnterCriticalSection( &ui.cs );
	ui.state = st;
	ui.progress = progress;
	if( status ) wcsncpy( ui.status, status, 299 );
	if( detail ) wcsncpy( ui.detail, detail, 299 ); else ui.detail[0] = 0;
	LeaveCriticalSection( &ui.cs );
	if( status ) LogLine( L"%ls %ls", status, detail ? detail : L"" );
	Refresh( );
}

static void SetProgress( int progress, const wchar_t *detail )
{
	EnterCriticalSection( &ui.cs );
	ui.progress = progress;
	if( detail ) wcsncpy( ui.detail, detail, 299 );
	LeaveCriticalSection( &ui.cs );
	Refresh( );
}

static int FileExists( const wchar_t *p )
{
	DWORD a = GetFileAttributesW( p );
	return a != INVALID_FILE_ATTRIBUTES && !( a & FILE_ATTRIBUTE_DIRECTORY );
}


static void MakeParentDirs( const wchar_t *path )
{
	wchar_t tmp[MAX_PATH * 2];
	wcsncpy( tmp, path, MAX_PATH * 2 - 1 );
	tmp[MAX_PATH * 2 - 1] = 0;
	for( wchar_t *p = tmp + 3; *p; p++ )
		if( *p == L'\\' )
		{
			*p = 0;
			CreateDirectoryW( tmp, NULL );
			*p = L'\\';
		}
}

static int HashFile( const wchar_t *path, char hex[65], long long *size )
{
	HANDLE h = CreateFileW( path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL );
	static uint8_t buf[1 << 16];
	DWORD got;
	sha256_t c;
	if( h == INVALID_HANDLE_VALUE )
		return 0;
	sha_init( &c );
	*size = 0;
	while( ReadFile( h, buf, sizeof( buf ), &got, NULL ) && got )
	{
		sha_update( &c, buf, got );
		*size += got;
	}
	CloseHandle( h );
	sha_final_hex( &c, hex );
	return 1;
}

static void Utf8ToWide( const char *s, wchar_t *out, int outlen )
{
	if( !MultiByteToWideChar( CP_UTF8, 0, s, -1, out, outlen ))
		out[0] = 0;
}

static int ProcessRunning( const wchar_t *exe, int kill )
{
	HANDLE snap = CreateToolhelp32Snapshot( TH32CS_SNAPPROCESS, 0 );
	PROCESSENTRY32W pe;
	int found = 0;
	if( snap == INVALID_HANDLE_VALUE )
		return 0;
	pe.dwSize = sizeof( pe );
	for( BOOL ok = Process32FirstW( snap, &pe ); ok; ok = Process32NextW( snap, &pe ))
		if( !_wcsicmp( pe.szExeFile, exe ))
		{
			/* the game and its broker: only the ones of this install (another copy of CS:OPS may be running) */
			if( _wcsicmp( exe, L"steam.exe" ))
			{
				wchar_t img[MAX_PATH * 2];
				DWORD n = MAX_PATH * 2;
				HANDLE q = OpenProcess( PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID );
				int ours = 1;
				if( q )
				{
					if( QueryFullProcessImageNameW( q, 0, img, &n ))
					{
						size_t gl = wcslen( g_game );
						ours = !_wcsnicmp( img, g_game, gl ) && img[gl] == L'\\';
					}
					CloseHandle( q );
				}
				if( !ours )
					continue;
			}
			found = 1;
			if( kill )
			{
				HANDLE p = OpenProcess( PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pe.th32ProcessID );
				if( p )
				{
					TerminateProcess( p, 0 );
					WaitForSingleObject( p, 3000 );
					CloseHandle( p );
				}
			}
		}
	CloseHandle( snap );
	return found;
}

/* ======================================================================= */
/* fetch: http(s) with WinHTTP, or a local file                           */
/* ======================================================================= */
typedef struct { uint8_t *data; size_t len, cap; } buf_t;

static void BufFree( buf_t *b ) { free( b->data ); memset( b, 0, sizeof( *b )); }

static int BufAppend( buf_t *b, const void *p, size_t n )
{
	if( b->len + n + 1 > b->cap )
	{
		size_t cap = b->cap ? b->cap * 2 : 65536;
		while( cap < b->len + n + 1 ) cap *= 2;
		uint8_t *d = realloc( b->data, cap );
		if( !d ) return 0;
		b->data = d; b->cap = cap;
	}
	memcpy( b->data + b->len, p, n );
	b->len += n;
	b->data[b->len] = 0;
	return 1;
}

static int IsUrl( const wchar_t *s )
{
	return !_wcsnicmp( s, L"http://", 7 ) || !_wcsnicmp( s, L"https://", 8 );
}

/* progress: called with the bytes received so far */
typedef void ( *fetchcb_t )( long long got, void *ctx );

static int FetchHttpOnce( const wchar_t *url, DWORD access, buf_t *out, fetchcb_t cb, void *ctx, wchar_t *err, int errlen )
{
	URL_COMPONENTS uc;
	wchar_t host[256], path[2048];
	HINTERNET ses = NULL, con = NULL, req = NULL;
	int ok = 0;
	DWORD status = 0, slen = sizeof( status );

	memset( &uc, 0, sizeof( uc ));
	uc.dwStructSize = sizeof( uc );
	uc.lpszHostName = host; uc.dwHostNameLength = 256;
	uc.lpszUrlPath = path; uc.dwUrlPathLength = 2048;
	if( !WinHttpCrackUrl( url, 0, 0, &uc ))
	{
		swprintf( err, errlen, T( L"invalid address" ) );
		return 0;
	}

	ses = WinHttpOpen( L"CSOPSLauncher/" LAUNCHER_VERSION, access, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0 );
	if( !ses ) goto fail;
	{
		/* Windows 7 / 8 WinHTTP does not enable TLS 1.2 by default: GitHub needs it */
		DWORD protos = 0x00000800 /* TLS 1.2 */ | 0x00002000 /* TLS 1.3 */;
		if( !WinHttpSetOption( ses, 84 /* WINHTTP_OPTION_SECURE_PROTOCOLS */, &protos, sizeof( protos )))
		{
			protos = 0x00000800;
			WinHttpSetOption( ses, 84, &protos, sizeof( protos ));
		}
	}
	WinHttpSetTimeouts( ses, 10000, 10000, 15000, 30000 );
	con = WinHttpConnect( ses, host, uc.nPort, 0 );
	if( !con ) goto fail;
	req = WinHttpOpenRequest( con, L"GET", path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0 );
	if( !req ) goto fail;
	if( !WinHttpSendRequest( req, L"Cache-Control: no-cache\r\n", (DWORD)-1L, WINHTTP_NO_REQUEST_DATA, 0, 0, 0 ) || !WinHttpReceiveResponse( req, NULL ))
		goto fail;
	WinHttpQueryHeaders( req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &slen, WINHTTP_NO_HEADER_INDEX );
	if( status != 200 )
	{
		swprintf( err, errlen, T( L"the server answered %lu" ), status );
		goto done;
	}
	for( ;; )
	{
		uint8_t chunk[65536];
		DWORD got = 0;
		if( !WinHttpReadData( req, chunk, sizeof( chunk ), &got ))
			goto fail;
		if( !got )
			break;
		if( !BufAppend( out, chunk, got ) || out->len > 400u * 1024 * 1024 )
		{
			swprintf( err, errlen, T( L"file too large" ) );
			goto done;
		}
		if( cb ) cb( (long long)out->len, ctx );
	}
	ok = 1;
	goto done;
fail:
	{
		DWORD e = GetLastError( );
		const wchar_t *why = T( L"no connection" );
		switch( e )
		{
		case 12007: why = T( L"server name not found (DNS, or the site is blocked)" ); break;
		case 12002: why = T( L"connection timed out" ); break;
		case 12029: case 12030: why = T( L"connection refused or cut (firewall, antivirus or VPN)" ); break;
		case 12175: case 12157: case 12045: case 12044: why = T( L"secure connection failed (TLS 1.2 missing, antivirus HTTPS scanning, or wrong system date)" ); break;
		}
		swprintf( err, errlen, T( L"%ls (error %lu)" ), why, e );
	}
done:
	if( req ) WinHttpCloseHandle( req );
	if( con ) WinHttpCloseHandle( con );
	if( ses ) WinHttpCloseHandle( ses );
	return ok;
}

/* several attempts: automatic proxy (8.1+), the system proxy, then no proxy */
static int FetchHttp( const wchar_t *url, buf_t *out, fetchcb_t cb, void *ctx, wchar_t *err, int errlen )
{
	static const DWORD modes[] = { 4 /* WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY */, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_ACCESS_TYPE_NO_PROXY, 4 };
	for( int i = 0; i < 4; i++ )
	{
		out->len = 0;
		err[0] = 0;
		if( FetchHttpOnce( url, modes[i], out, cb, ctx, err, errlen ))
			return 1;
		if( wcsstr( err, L" 404" ))
			return 0; /* missing file: retrying will not help */
		LogLine( L"download attempt %d failed: %ls (%ls)", i + 1, err, url );
		if( i == 2 )
			Sleep( 2000 );
	}
	return 0;
}

static int Fetch( const wchar_t *src, buf_t *out, fetchcb_t cb, void *ctx, wchar_t *err, int errlen )
{
	if( IsUrl( src ))
		return FetchHttp( src, out, cb, ctx, err, errlen );

	HANDLE h = CreateFileW( src, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL );
	uint8_t chunk[65536];
	DWORD got;
	if( h == INVALID_HANDLE_VALUE )
	{
		swprintf( err, errlen, T( L"file not found" ) );
		return 0;
	}
	while( ReadFile( h, chunk, sizeof( chunk ), &got, NULL ) && got )
	{
		BufAppend( out, chunk, got );
		if( cb ) cb( (long long)out->len, ctx );
	}
	CloseHandle( h );
	return 1;
}

/* "dir" of a manifest location (keeps the trailing separator) */
static void LocationDir( const wchar_t *loc, wchar_t *out, int outlen )
{
	wcsncpy( out, loc, outlen - 1 );
	out[outlen - 1] = 0;
	wchar_t *a = wcsrchr( out, L'/' ), *b = wcsrchr( out, L'\\' );
	wchar_t *s = a > b ? a : b;
	if( s ) s[1] = 0; else out[0] = 0;
}

/* resolve "rel" (forward slashes) against the directory "dir" */
static void JoinLocation( const wchar_t *dir, const wchar_t *rel, wchar_t *out, int outlen )
{
	if( IsUrl( rel ) || ( rel[0] && rel[1] == L':' ) || rel[0] == L'\\' )
		wcsncpy( out, rel, outlen - 1 );
	else
		swprintf( out, outlen, L"%ls%ls", dir, rel );
	out[outlen - 1] = 0;
	if( !IsUrl( out ))
		for( wchar_t *p = out; *p; p++ )
			if( *p == L'/' ) *p = L'\\';
}

/* ======================================================================= */
/* manifest                                                                */
/* ======================================================================= */
typedef struct { char sha[65]; long long size; char rel[260]; } mfile_t;

static struct
{
	char version[80];
	char base[1024];
	char launcher_sha[65], launcher_path[260];
	long long launcher_size;
	char notes[6000];
	char notes_fr[6000]; /* "notefr <text>" lines (older launchers ignore them) */
	int nfiles;
	mfile_t files[MAX_FILES];
} man;

static int SafeRelPath( const char *rel )
{
	if( !rel[0] || rel[0] == '/' || rel[0] == '\\' || strchr( rel, ':' ) || strstr( rel, ".." ))
		return 0;
	for( const char *p = rel; *p; p++ )
		if( (unsigned char)*p < 32 || *p == '"' || *p == '*' || *p == '?' || *p == '<' || *p == '>' || *p == '|' )
			return 0;
	return 1;
}

static int ParseManifest( char *text )
{
	char *line, *next;
	int header = 0;
	memset( &man, 0, sizeof( man ));
	for( line = text; line && *line; line = next )
	{
		next = strchr( line, '\n' );
		if( next ) *next++ = 0;
		size_t l = strlen( line );
		while( l && ( line[l-1] == '\r' || line[l-1] == ' ' )) line[--l] = 0;
		if( !header )
		{
			if( strncmp( line, "cstest-manifest 1", 17 ))
				return 0;
			header = 1;
			continue;
		}
		if( !strncmp( line, "version ", 8 ))
			snprintf( man.version, sizeof( man.version ), "%s", line + 8 );
		else if( !strncmp( line, "base ", 5 ))
			snprintf( man.base, sizeof( man.base ), "%s", line + 5 );
		else if( !strncmp( line, "note", 4 ) && ( line[4] == ' ' || !line[4] ))
		{
			size_t n = strlen( man.notes );
			snprintf( man.notes + n, sizeof( man.notes ) - n, "%s\r\n", line[4] ? line + 5 : "" );
		}
		else if( !strncmp( line, "notefr", 6 ) && ( line[6] == ' ' || !line[6] ))
		{
			size_t n = strlen( man.notes_fr );
			snprintf( man.notes_fr + n, sizeof( man.notes_fr ) - n, "%s\r\n", line[6] ? line + 7 : "" );
		}
		else if( !strncmp( line, "launcher ", 9 ))
		{
			if( sscanf( line + 9, "%64s %lld %259s", man.launcher_sha, &man.launcher_size, man.launcher_path ) != 3 || !SafeRelPath( man.launcher_path ))
				man.launcher_path[0] = 0;
		}
		else if( !strncmp( line, "file ", 5 ) && man.nfiles < MAX_FILES )
		{
			mfile_t *f = &man.files[man.nfiles];
			if( sscanf( line + 5, "%64s %lld %259s", f->sha, &f->size, f->rel ) == 3 && strlen( f->sha ) == 64 && SafeRelPath( f->rel ))
				man.nfiles++;
		}
	}
	return header && man.version[0];
}

/* ======================================================================= */
/* config                                                                  */
/* ======================================================================= */
static void ReadUpdateUrl( wchar_t *out, int outlen )
{
	wchar_t path[MAX_PATH];
	char line[2048];
	FILE *f;
	wcsncpy( out, DEFAULT_UPDATE_URL, outlen - 1 );
	out[outlen - 1] = 0;
	swprintf( path, MAX_PATH, L"%ls\\launcher.cfg", g_root );
	if( !( f = _wfopen( path, L"rb" )))
		return;
	while( fgets( line, sizeof( line ), f ))
	{
		char *v = line;
		size_t l = strlen( line );
		while( l && ( line[l-1] == '\n' || line[l-1] == '\r' || line[l-1] == ' ' )) line[--l] = 0;
		if( !strncmp( v, "\xEF\xBB\xBF", 3 )) v += 3; /* UTF-8 BOM */
		if( !strncmp( v, "update_url=", 11 ))
		{
			wchar_t w[2048];
			Utf8ToWide( v + 11, w, 2048 );
			if( IsUrl( w ) || ( w[0] && w[1] == L':' ) || !w[0] )
				wcsncpy( out, w, outlen - 1 );
			else
				swprintf( out, outlen, L"%ls\\%ls", g_root, w ); /* relative to the launcher */
			out[outlen - 1] = 0;
		}
	}
	fclose( f );
}

static void ReadInstalledVersion( void )
{
	wchar_t path[MAX_PATH];
	char v[80] = "";
	FILE *f;
	swprintf( path, MAX_PATH, L"%ls\\cstest_version.txt", g_game );
	if(( f = _wfopen( path, L"rb" )))
	{
		if( fgets( v, sizeof( v ), f ))
			v[strcspn( v, "\r\n" )] = 0;
		fclose( f );
	}
	EnterCriticalSection( &ui.cs );
	if( v[0] ) Utf8ToWide( v, ui.version, 80 ); else wcscpy( ui.version, L"-" );
	LeaveCriticalSection( &ui.cs );
}

/* the game shows these notes once on its main menu (cstrike/csops_whatsnew.txt) */
static void WriteWhatsNew( const char *v, const char *notes )
{
	wchar_t path[MAX_PATH];
	FILE *f;
	if( !v || !v[0] || !notes || !notes[0] )
		return;
	swprintf( path, MAX_PATH, L"%ls\\cstrike\\csops_whatsnew.txt", g_game );
	if(( f = _wfopen( path, L"wb" )))
	{
		fprintf( f, "%s\n%s", v, notes );
		fclose( f );
	}
}

/* release notes of the last manifest read, in both languages */
static char g_notesVer[80], g_notesEn[6000], g_notesFr[6000];
/* release notes panel: scroll position and heights, in pixels */
static int g_notesScroll, g_notesH, g_notesView; /* pixels */

static void ApplyNotesLanguage( void )
{
	const char *n = ( g_fr && g_notesFr[0] ) ? g_notesFr : g_notesEn;
	EnterCriticalSection( &ui.cs );
	Utf8ToWide( n, ui.notes, 6000 );
	g_notesScroll = 0;
	LeaveCriticalSection( &ui.cs );
}

static void WriteInstalledVersion( const char *v )
{
	wchar_t path[MAX_PATH];
	FILE *f;
	swprintf( path, MAX_PATH, L"%ls\\cstest_version.txt", g_game );
	if(( f = _wfopen( path, L"wb" )))
	{
		fprintf( f, "%s\n", v );
		fclose( f );
	}
	ReadInstalledVersion( );
}

/* ======================================================================= */
/* install from Steam                                                      */
/* ======================================================================= */
static wchar_t g_hlpath[MAX_PATH]; /* chosen by the player when not found */

static int IsHalfLifeDir( const wchar_t *dir )
{
	wchar_t p[MAX_PATH * 2];
	swprintf( p, MAX_PATH * 2, L"%ls\\cstrike\\liblist.gam", dir );
	if( !FileExists( p ))
		return 0;
	swprintf( p, MAX_PATH * 2, L"%ls\\valve\\liblist.gam", dir );
	return FileExists( p );
}

static int GameInstalled( void )
{
	return IsHalfLifeDir( g_game );
}

/* before the first install: the folder of CSOPS.exe must hold nothing else than the launcher's
   own files (its log, settings, an interrupted install in "game"), hidden system files apart */
static int RootFolderIsEmpty( void )
{
	static const wchar_t *own[] = { L"launcher.log", L"launcher.cfg", L"csops_settings.txt", L"game" };
	const wchar_t *selfName = wcsrchr( g_self, L'\\' ) ? wcsrchr( g_self, L'\\' ) + 1 : g_self;
	wchar_t pat[MAX_PATH], old[MAX_PATH];
	WIN32_FIND_DATAW fd;
	swprintf( pat, MAX_PATH, L"%ls\\*", g_root );
	swprintf( old, MAX_PATH, L"%ls.old", selfName );
	HANDLE h = FindFirstFileW( pat, &fd );
	if( h == INVALID_HANDLE_VALUE )
		return 1;
	int empty = 1;
	do
	{
		const wchar_t *n = fd.cFileName;
		if( !wcscmp( n, L"." ) || !wcscmp( n, L".." ))
			continue;
		if(( fd.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN ) && ( fd.dwFileAttributes & FILE_ATTRIBUTE_SYSTEM ))
			continue; /* desktop.ini... */
		if( !_wcsicmp( n, selfName ) || !_wcsicmp( n, old ))
			continue;
		int known = 0;
		for( size_t i = 0; i < sizeof( own ) / sizeof( own[0] ); i++ )
			if( !_wcsicmp( n, own[i] ))
				known = 1;
		if( !known )
			empty = 0;
	} while( empty && FindNextFileW( h, &fd ));
	FindClose( h );
	return empty;
}

static void FixSlashes( wchar_t *s )
{
	for( ; *s; s++ ) if( *s == L'/' ) *s = L'\\';
}

static int TryLibrary( const wchar_t *lib, wchar_t *out )
{
	wchar_t p[MAX_PATH];
	swprintf( p, MAX_PATH, L"%ls\\steamapps\\common\\Half-Life", lib );
	FixSlashes( p );
	if( IsHalfLifeDir( p ))
	{
		wcscpy( out, p );
		return 1;
	}
	return 0;
}

static int FindSteamHalfLife( wchar_t *out )
{
	wchar_t steam[MAX_PATH] = L"", vdf[MAX_PATH];
	DWORD len = sizeof( steam );
	FILE *f;

	if( RegGetValueW( HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", RRF_RT_REG_SZ, NULL, steam, &len ) != ERROR_SUCCESS )
	{
		len = sizeof( steam );
		if( RegGetValueW( HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Valve\\Steam", L"InstallPath", RRF_RT_REG_SZ, NULL, steam, &len ) != ERROR_SUCCESS )
			wcscpy( steam, L"C:\\Program Files (x86)\\Steam" );
	}
	FixSlashes( steam );
	if( TryLibrary( steam, out ))
		return 1;

	/* other Steam libraries */
	swprintf( vdf, MAX_PATH, L"%ls\\steamapps\\libraryfolders.vdf", steam );
	if(( f = _wfopen( vdf, L"rb" )))
	{
		char line[1024];
		while( fgets( line, sizeof( line ), f ))
		{
			char *k = strstr( line, "\"path\"" ), *a, *b;
			char path[1024];
			size_t n = 0;
			if( !k || !( a = strchr( k + 6, '"' )) || !( b = strrchr( a + 1, '"' )) || b <= a )
				continue;
			for( char *p = a + 1; p < b && n < sizeof( path ) - 1; p++ )
			{
				if( *p == '\\' && p[1] == '\\' ) p++;
				path[n++] = *p;
			}
			path[n] = 0;
			wchar_t w[MAX_PATH];
			Utf8ToWide( path, w, MAX_PATH );
			if( TryLibrary( w, out ))
			{
				fclose( f );
				return 1;
			}
		}
		fclose( f );
	}
	return 0;
}

typedef struct { long long files, bytes, done_bytes, done_files; int failed; } copystat_t;

static int IsDownloadsDir( const wchar_t *name )
{
	size_t n = wcslen( name ), k = wcslen( L"_downloads" );
	return n > k && !_wcsicmp( name + n - k, L"_downloads" );
}

static void CopyTree( const wchar_t *src, const wchar_t *dst, copystat_t *st, int count_only )
{
	wchar_t pat[MAX_PATH * 2];
	WIN32_FIND_DATAW fd;
	HANDLE h;
	swprintf( pat, MAX_PATH * 2, L"%ls\\*", src );
	if(( h = FindFirstFileW( pat, &fd )) == INVALID_HANDLE_VALUE )
		return;
	if( !count_only )
		CreateDirectoryW( dst, NULL );
	do
	{
		wchar_t s[MAX_PATH * 2], d[MAX_PATH * 2];
		if( !wcscmp( fd.cFileName, L"." ) || !wcscmp( fd.cFileName, L".." ))
			continue;
		swprintf( s, MAX_PATH * 2, L"%ls\\%ls", src, fd.cFileName );
		swprintf( d, MAX_PATH * 2, L"%ls\\%ls", dst, fd.cFileName );
		if( fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY )
		{
			/* content downloaded from community servers (cstrike_downloads...) is not copied:
			   the folder is only created, the game fills it again when needed */
			if( IsDownloadsDir( fd.cFileName ))
			{
				if( !count_only )
					CreateDirectoryW( d, NULL );
				continue;
			}
			if( !( fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT ))
				CopyTree( s, d, st, count_only );
			continue;
		}
		long long size = ( (long long)fd.nFileSizeHigh << 32 ) | fd.nFileSizeLow;
		if( count_only )
		{
			st->files++;
			st->bytes += size;
			continue;
		}
		WIN32_FILE_ATTRIBUTE_DATA da;
		int same = GetFileAttributesExW( d, GetFileExInfoStandard, &da )
			&& da.nFileSizeHigh == fd.nFileSizeHigh && da.nFileSizeLow == fd.nFileSizeLow
			&& !CompareFileTime( &da.ftLastWriteTime, &fd.ftLastWriteTime );
		if( !same && !CopyFileW( s, d, FALSE ))
		{
			st->failed++;
			LogLine( L"cannot copy: %ls (error %lu)", s, GetLastError( ));
		}
		st->done_bytes += size;
		st->done_files++;
		if( !( st->done_files & 15 ))
		{
			wchar_t det[128];
			swprintf( det, 128, T( L"%lld / %lld files" ), st->done_files, st->files );
			SetProgress( st->bytes ? (int)( st->done_bytes * 1000 / st->bytes ) : 0, det );
		}
	} while( FindNextFileW( h, &fd ));
	FindClose( h );
}

static int InstallFromSteam( void )
{
	wchar_t hl[MAX_PATH];
	copystat_t st;

	if( g_hlpath[0] && IsHalfLifeDir( g_hlpath ))
		wcscpy( hl, g_hlpath );
	else if( !FindSteamHalfLife( hl ))
	{
		SetStatus( ST_NEED_HL, -1, L"Steam Half-Life not found.",
			L"Select your Steam Half-Life folder (Steam > Half-Life > Manage > Browse local files)." );
		return 0;
	}
	LogLine( L"Steam source: %ls", hl );
	memset( &st, 0, sizeof( st ));
	SetStatus( ST_BUSY, 0, L"Installing: copying your Steam Half-Life...", L"Your Steam folder is not modified." );
	CopyTree( hl, g_game, &st, 1 );
	CopyTree( hl, g_game, &st, 0 );
	{
		wchar_t dl[MAX_PATH];
		swprintf( dl, MAX_PATH, L"%ls\\cstrike_downloads", g_game );
		CreateDirectoryW( dl, NULL );
	}
	if( st.failed || !GameInstalled( ))
	{
		wchar_t det[200];
		swprintf( det, 200, T( L"%d file(s) could not be copied (see launcher.log). Close Steam or the game and try again." ), st.failed );
		SetStatus( ST_ERROR, -1, L"The copy failed.", det );
		return 0;
	}
	return 1;
}

/* ======================================================================= */
/* update                                                                  */
/* ======================================================================= */
typedef struct { long long base, total; const wchar_t *name; } dlctx_t;

static void DownloadProgress( long long got, void *p )
{
	dlctx_t *c = p;
	wchar_t det[200];
	long long done = c->base + got;
	swprintf( det, 200, L"%ls  -  %.1f / %.1f Mo", c->name, done / 1048576.0, c->total / 1048576.0 );
	SetProgress( c->total ? (int)( done * 1000 / c->total ) : 0, det );
}

/* replaces "dst" by the downloaded data (checked against sha/size) */
static int InstallBlob( const buf_t *b, const char *sha, long long size, const wchar_t *dst, wchar_t *err, int errlen )
{
	char got[65];
	wchar_t tmp[MAX_PATH * 2];
	HANDLE h;
	DWORD wr;

	sha_hex( b->data, b->len, got );
	if( (long long)b->len != size || strcmp( got, sha ))
	{
		swprintf( err, errlen, T( L"downloaded file is corrupted or not published yet (try again in a few minutes)" ) );
		return 0;
	}
	swprintf( tmp, MAX_PATH * 2, L"%ls.dl", dst );
	MakeParentDirs( dst );
	h = CreateFileW( tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL );
	if( h == INVALID_HANDLE_VALUE )
	{
		swprintf( err, errlen, T( L"cannot write the file (permissions?)" ) );
		return 0;
	}
	if( !WriteFile( h, b->data, (DWORD)b->len, &wr, NULL ) || wr != b->len )
	{
		CloseHandle( h );
		DeleteFileW( tmp );
		swprintf( err, errlen, T( L"disk full?" ) );
		return 0;
	}
	FlushFileBuffers( h );
	CloseHandle( h );
	if( !MoveFileExW( tmp, dst, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH ))
	{
		DeleteFileW( tmp );
		swprintf( err, errlen, T( L"file in use by another program (close the game)" ) );
		return 0;
	}
	return 1;
}

static int g_updateWarn; /* the update step left a message worth keeping */
static wchar_t g_fetchErr[256]; /* why the manifest could not be read */

/* 1: up to date or updated, 0: error (status set), 2: the launcher restarts */
static int UpdateFromManifest( void )
{
	g_updateWarn = 0;
	g_fetchErr[0] = 0;
	wchar_t src[2048], dir[2048], err[256] = L"", wver[80];
	buf_t b = { 0 };

	ReadUpdateUrl( src, 2048 );
	if( !src[0] )
	{
		SetStatus( ST_READY, -1, L"Updates are not configured.", L"Add update_url=... to launcher.cfg." );
		g_updateWarn = 1;
		return 1;
	}
	SetStatus( ST_BUSY, -1, L"Checking for updates...", NULL );
	LogLine( L"manifest: %ls", src );
	if( !Fetch( src, &b, NULL, NULL, err, 256 ) || !ParseManifest( (char *)b.data ))
	{
		BufFree( &b );
		if( !err[0] ) wcscpy( err, T( L"unreadable manifest" ));
		wcsncpy( g_fetchErr, err, 255 );
		SetStatus( GameInstalled( ) ? ST_READY : ST_ERROR, -1, L"Could not check for updates.", err );
		g_updateWarn = 1;
		return GameInstalled( );
	}
	BufFree( &b );
	LocationDir( src, dir, 2048 );

	Utf8ToWide( man.version, wver, 80 );
	snprintf( g_notesVer, sizeof( g_notesVer ), "%s", man.version );
	snprintf( g_notesEn, sizeof( g_notesEn ), "%s", man.notes );
	snprintf( g_notesFr, sizeof( g_notesFr ), "%s", man.notes_fr );
	ApplyNotesLanguage( );

	/* launcher first: a new launcher may know how to update the rest */
	if( man.launcher_path[0] )
	{
		char mine[65];
		long long size;
		if( HashFile( g_self, mine, &size ) && strcmp( mine, man.launcher_sha ))
		{
			wchar_t rel[260], url[2048], fresh[MAX_PATH], old[MAX_PATH];
			dlctx_t c = { 0, man.launcher_size, L"CSOPS.exe" };
			Utf8ToWide( man.launcher_path, rel, 260 );
			JoinLocation( dir, rel, url, 2048 );
			SetStatus( ST_BUSY, 0, L"Updating the launcher...", NULL );
			swprintf( fresh, MAX_PATH, L"%ls.new", g_self );
			swprintf( old, MAX_PATH, L"%ls.old", g_self );
			if( Fetch( url, &b, DownloadProgress, &c, err, 256 ) && InstallBlob( &b, man.launcher_sha, man.launcher_size, fresh, err, 256 ))
			{
				BufFree( &b );
				DeleteFileW( old );
				if( MoveFileExW( g_self, old, MOVEFILE_REPLACE_EXISTING ) && MoveFileExW( fresh, g_self, MOVEFILE_REPLACE_EXISTING ))
				{
					STARTUPINFOW si = { sizeof( si ) };
					PROCESS_INFORMATION pi;
					wchar_t cmd[MAX_PATH + 32];
					swprintf( cmd, MAX_PATH + 32, L"\"%ls\" --updated", g_self );
					LogLine( L"launcher updated, restarting" );
					if( CreateProcessW( g_self, cmd, NULL, NULL, FALSE, 0, NULL, g_root, &si, &pi ))
					{
						CloseHandle( pi.hThread );
						CloseHandle( pi.hProcess );
						return 2;
					}
				}
				/* could not swap: keep the old launcher */
				MoveFileExW( old, g_self, MOVEFILE_REPLACE_EXISTING );
				LogLine( L"cannot replace the launcher (error %lu)", GetLastError( ));
			}
			else
			{
				BufFree( &b );
				LogLine( L"launcher update failed: %ls", err );
			}
		}
	}

	/* game files */
	static int todo[MAX_FILES];
	int ntodo = 0;
	long long total = 0;
	SetStatus( ST_BUSY, 0, L"Checking files...", NULL );
	for( int i = 0; i < man.nfiles; i++ )
	{
		wchar_t rel[260], path[MAX_PATH * 2];
		char hex[65];
		long long size;
		Utf8ToWide( man.files[i].rel, rel, 260 );
		FixSlashes( rel );
		swprintf( path, MAX_PATH * 2, L"%ls\\%ls", g_game, rel );
		if( !HashFile( path, hex, &size ) || size != man.files[i].size || strcmp( hex, man.files[i].sha ))
		{
			todo[ntodo++] = i;
			total += man.files[i].size;
		}
		if( !( i & 7 ))
			SetProgress( i * 1000 / ( man.nfiles ? man.nfiles : 1 ), NULL );
	}

	if( ntodo )
	{
		if( ProcessRunning( L"xash3d.exe", 0 ))
		{
			SetStatus( ST_ERROR, -1, L"An update is available: close the game.", L"Then click \"Check for updates\"." );
			return 0;
		}
		ProcessRunning( L"steam-broker.exe", 1 ); /* ours: restarted with the game */
		LogLine( L"%d file(s) to update (%lld bytes)", ntodo, total );

		wchar_t basedir[2048], wbase[1024];
		Utf8ToWide( man.base, wbase, 1024 );
		JoinLocation( dir, wbase, basedir, 2048 );
		if( basedir[0] )
		{
			size_t l = wcslen( basedir );
			if( basedir[l-1] != L'/' && basedir[l-1] != L'\\' )
				wcscat( basedir, IsUrl( basedir ) ? L"/" : L"\\" );
		}

		long long done = 0;
		wchar_t title[160];
		swprintf( title, 160, T( L"Updating to %ls..." ), wver );
		SetStatus( ST_BUSY, 0, title, NULL );
		for( int k = 0; k < ntodo; k++ )
		{
			mfile_t *f = &man.files[todo[k]];
			wchar_t rel[260], url[2048], path[MAX_PATH * 2];
			const wchar_t *name;
			Utf8ToWide( f->rel, rel, 260 );
			JoinLocation( basedir, rel, url, 2048 );
			FixSlashes( rel );
			swprintf( path, MAX_PATH * 2, L"%ls\\%ls", g_game, rel );
			name = wcsrchr( rel, L'\\' ) ? wcsrchr( rel, L'\\' ) + 1 : rel;
			dlctx_t c = { done, total, name };
			memset( &b, 0, sizeof( b ));
			if( !Fetch( url, &b, DownloadProgress, &c, err, 256 ) || !InstallBlob( &b, f->sha, f->size, path, err, 256 ))
			{
				wchar_t det[400];
				BufFree( &b );
				swprintf( det, 400, L"%ls : %ls", rel, err );
				SetStatus( ST_ERROR, -1, L"The update failed.", det );
				return 0;
			}
			BufFree( &b );
			done += f->size;
		}
		LogLine( L"update %ls installed", wver );
	}
	WriteWhatsNew( man.version, ( g_fr && man.notes_fr[0] ) ? man.notes_fr : man.notes );
	WriteInstalledVersion( man.version );
	return 1;
}

/* ======================================================================= */
/* worker                                                                  */
/* ======================================================================= */
static volatile LONG g_busy;

static int Playable( void )
{
	wchar_t p[MAX_PATH];
	swprintf( p, MAX_PATH, L"%ls\\xash3d.exe", g_game );
	return GameInstalled( ) && FileExists( p );
}

static DWORD WINAPI Worker( LPVOID unused )
{
	(void)unused;
	int r;

	if( !GameInstalled( ) && !InstallFromSteam( ))
		goto out;

	r = UpdateFromManifest( );
	if( r == 2 )
	{
		PostMessageW( g_wnd, WM_CLOSE, 0, 0 );
		goto out;
	}
	if( r == 1 )
	{
		if( Playable( ))
		{
			if( !g_updateWarn )
			{
				wchar_t msg[160];
				EnterCriticalSection( &ui.cs );
				swprintf( msg, 160, T( L"Ready to play  -  version %ls" ), ui.version );
				LeaveCriticalSection( &ui.cs );
				SetStatus( ST_READY, -1, msg, NULL );
			}
		}
		else if( g_fetchErr[0] )
		{
			wchar_t det[300];
			swprintf( det, 300, T( L"%ls. Check your connection / antivirus, then click \"Check for updates\"." ), g_fetchErr );
			SetStatus( ST_ERROR, -1, L"Could not download the game files.", det );
		}
		else
			SetStatus( ST_ERROR, -1, L"Client files are missing.", L"No update source provided the client (launcher.cfg)." );
	}
out:
	EnterCriticalSection( &ui.cs );
	ui.playable = Playable( );
	LeaveCriticalSection( &ui.cs );
	InterlockedExchange( &g_busy, 0 );
	Refresh( );
	return 0;
}

static void StartWorker( void )
{
	if( InterlockedCompareExchange( &g_busy, 1, 0 ))
		return;
	EnterCriticalSection( &ui.cs );
	ui.state = ST_BUSY;
	LeaveCriticalSection( &ui.cs );
	HANDLE t = CreateThread( NULL, 0, Worker, NULL, 0, NULL );
	if( t ) CloseHandle( t ); else InterlockedExchange( &g_busy, 0 );
}

/* ======================================================================= */
/* play                                                                    */
/* ======================================================================= */
static DWORD g_startErr; /* last CreateProcess error of StartIn */

/* errors of Windows application control (Smart App Control / App Control for Business) */
static int AppControlBlocked( DWORD e )
{
	return e == 4551 /* ERROR_SYSTEM_INTEGRITY_POLICY_VIOLATION */ || ( e >= 4555 && e <= 4560 ) /* reputation */;
}

static int StartIn( const wchar_t *exe, const wchar_t *args )
{
	STARTUPINFOW si = { sizeof( si ) };
	PROCESS_INFORMATION pi;
	wchar_t path[MAX_PATH * 2], cmd[MAX_PATH * 3];
	swprintf( path, MAX_PATH * 2, L"%ls\\%ls", g_game, exe );
	if( !FileExists( path ))
		return 0;
	swprintf( cmd, MAX_PATH * 3, L"\"%ls\" %ls", path, args ? args : L"" );
	if( !CreateProcessW( path, cmd, NULL, NULL, FALSE, 0, NULL, g_game, &si, &pi ))
	{
		g_startErr = GetLastError( );
		LogLine( L"cannot start: %ls (error %lu)", exe, g_startErr );
		return 0;
	}
	CloseHandle( pi.hThread );
	CloseHandle( pi.hProcess );
	return 1;
}

static void ApplyPendingDevFiles( void )
{
	/* files dropped by the developer tools (same as Jouer.bat) */
	static const wchar_t *pend[][2] = {
		{ L"steam-broker.exe.new", L"steam-broker.exe" }, { L"xash.dll.new", L"xash.dll" }, { L"ref_gl.dll.new", L"ref_gl.dll" },
		{ L"xash.dll.j3", L"xash.dll" }, { L"cstrike\\cl_dlls\\client.dll.new", L"cstrike\\cl_dlls\\client.dll" },
		{ L"cstrike\\cl_dlls\\client.dll.j3", L"cstrike\\cl_dlls\\client.dll" }, { L"cstrike\\cl_dlls\\menu.dll.j3", L"cstrike\\cl_dlls\\menu.dll" } };
	for( size_t i = 0; i < sizeof( pend ) / sizeof( pend[0] ); i++ )
	{
		wchar_t a[MAX_PATH * 2], b[MAX_PATH * 2];
		swprintf( a, MAX_PATH * 2, L"%ls\\%ls", g_game, pend[i][0] );
		swprintf( b, MAX_PATH * 2, L"%ls\\%ls", g_game, pend[i][1] );
		if( FileExists( a ))
			MoveFileExW( a, b, MOVEFILE_REPLACE_EXISTING );
	}
}

/* the in-game "What's new" window in the chosen language (same version: it is not shown again) */
static void RefreshWhatsNew( void )
{
	wchar_t v[80];
	if( !g_notesVer[0] )
		return;
	Utf8ToWide( g_notesVer, v, 80 );
	EnterCriticalSection( &ui.cs );
	int same = !wcscmp( v, ui.version );
	LeaveCriticalSection( &ui.cs );
	if( same )
		WriteWhatsNew( g_notesVer, ( g_fr && g_notesFr[0] ) ? g_notesFr : g_notesEn );
}

static int Play( void )
{
	RefreshWhatsNew( );
	if( ProcessRunning( L"xash3d.exe", 0 ))
	{
		SetStatus( ST_READY, -1, L"The game is already running.", NULL );
		return 0;
	}
	ProcessRunning( L"steam-broker.exe", 1 );
	ApplyPendingDevFiles( );
	if( !ProcessRunning( L"steam.exe", 0 ))
		ShellExecuteW( NULL, L"open", L"steam://open/minigameslist", NULL, NULL, SW_SHOWMINNOACTIVE );
	g_startErr = 0;
	const int broker = StartIn( L"steam-broker.exe", NULL );
	const DWORD brokerErr = broker ? 0 : g_startErr;
	g_startErr = 0;
	const int game = StartIn( L"xash3d.exe", g_fr ? L"-game cstrike -dll dlls/yapb.dll -log -language french" : L"-game cstrike -dll dlls/yapb.dll -log -language english" );
	if(( !game && AppControlBlocked( g_startErr )) || AppControlBlocked( brokerErr ))
	{
		/* Smart App Control: explain, and open its settings page if the player wants */
		SetStatus( ST_ERROR, -1, L"Windows blocked the game (Smart App Control).", L"Click PLAY again once it is allowed." );
		LogLine( L"blocked by Windows application control (Smart App Control)" );
		if( MessageBoxW( g_wnd, T( SAC_TEXT_EN ), T( L"Windows blocked the game" ), MB_ICONWARNING | MB_YESNO ) == IDYES )
		{
			if( (INT_PTR)ShellExecuteW( NULL, L"open", L"windowsdefender://smartapp/", NULL, NULL, SW_SHOWNORMAL ) <= 32 )
				ShellExecuteW( NULL, L"open", L"windowsdefender://appbrowser/", NULL, NULL, SW_SHOWNORMAL );
		}
		return 0;
	}
	if( !game )
	{
		SetStatus( ST_ERROR, -1, L"Could not start the game.", L"See launcher.log." );
		return 0;
	}
	LogLine( L"game started" );
	return 1;
}

/* ======================================================================= */
/* logs: a zip (stored) on the desktop                                     */
/* ======================================================================= */
static uint32_t crc_table[256];

static uint32_t Crc32( const uint8_t *p, size_t n )
{
	uint32_t c = 0xFFFFFFFFu;
	if( !crc_table[1] )
		for( uint32_t i = 0; i < 256; i++ )
		{
			uint32_t k = i;
			for( int j = 0; j < 8; j++ ) k = k & 1 ? 0xEDB88320u ^ ( k >> 1 ) : k >> 1;
			crc_table[i] = k;
		}
	while( n-- ) c = crc_table[( c ^ *p++ ) & 0xFF] ^ ( c >> 8 );
	return ~c;
}

typedef struct { FILE *f; buf_t central; int count; } zip_t;

static void Put16( buf_t *b, uint16_t v ) { uint8_t x[2] = { v & 0xFF, v >> 8 }; BufAppend( b, x, 2 ); }
static void Put32( buf_t *b, uint32_t v ) { uint8_t x[4] = { v & 0xFF, ( v >> 8 ) & 0xFF, ( v >> 16 ) & 0xFF, v >> 24 }; BufAppend( b, x, 4 ); }

static void ZipAdd( zip_t *z, const char *name, const uint8_t *data, size_t len )
{
	buf_t h = { 0 };
	uint32_t crc = Crc32( data, len ), off = (uint32_t)ftell( z->f );
	uint16_t nl = (uint16_t)strlen( name );
	SYSTEMTIME t;
	GetLocalTime( &t );
	uint16_t dtime = ( t.wHour << 11 ) | ( t.wMinute << 5 ) | ( t.wSecond / 2 );
	uint16_t ddate = (( t.wYear - 1980 ) << 9 ) | ( t.wMonth << 5 ) | t.wDay;

	Put32( &h, 0x04034b50 ); Put16( &h, 20 ); Put16( &h, 0x0800 /* utf-8 */ ); Put16( &h, 0 );
	Put16( &h, dtime ); Put16( &h, ddate ); Put32( &h, crc ); Put32( &h, (uint32_t)len ); Put32( &h, (uint32_t)len );
	Put16( &h, nl ); Put16( &h, 0 ); BufAppend( &h, name, nl );
	fwrite( h.data, 1, h.len, z->f );
	fwrite( data, 1, len, z->f );
	BufFree( &h );

	buf_t *c = &z->central;
	Put32( c, 0x02014b50 ); Put16( c, 20 ); Put16( c, 20 ); Put16( c, 0x0800 ); Put16( c, 0 );
	Put16( c, dtime ); Put16( c, ddate ); Put32( c, crc ); Put32( c, (uint32_t)len ); Put32( c, (uint32_t)len );
	Put16( c, nl ); Put16( c, 0 ); Put16( c, 0 ); Put16( c, 0 ); Put16( c, 0 ); Put32( c, 0 ); Put32( c, off );
	BufAppend( c, name, nl );
	z->count++;
}

static void ZipAddFile( zip_t *z, const char *name, const wchar_t *path, size_t maxtail )
{
	buf_t b = { 0 };
	wchar_t err[64];
	if( !FileExists( path ) || !Fetch( path, &b, NULL, NULL, err, 64 ))
		return;
	if( b.len > maxtail ) /* keep the end of big logs */
		ZipAdd( z, name, b.data + b.len - maxtail, maxtail );
	else
		ZipAdd( z, name, b.data, b.len );
	BufFree( &b );
}

static void ZipClose( zip_t *z )
{
	buf_t e = { 0 };
	uint32_t off = (uint32_t)ftell( z->f );
	fwrite( z->central.data, 1, z->central.len, z->f );
	Put32( &e, 0x06054b50 ); Put16( &e, 0 ); Put16( &e, 0 ); Put16( &e, (uint16_t)z->count ); Put16( &e, (uint16_t)z->count );
	Put32( &e, (uint32_t)z->central.len ); Put32( &e, off ); Put16( &e, 0 );
	fwrite( e.data, 1, e.len, z->f );
	BufFree( &e );
	BufFree( &z->central );
	fclose( z->f );
}

static void CollectLogs( void )
{
	wchar_t desk[MAX_PATH], zipath[MAX_PATH * 2], p[MAX_PATH * 2];
	SYSTEMTIME t;
	zip_t z = { 0 };
	char info[2048];
	OSVERSIONINFOEXW ov = { sizeof( ov ) };
	typedef LONG ( WINAPI *rtlgv_t )( OSVERSIONINFOEXW * );
	rtlgv_t rtl = (rtlgv_t)GetProcAddress( GetModuleHandleW( L"ntdll.dll" ), "RtlGetVersion" );

	if( FAILED( SHGetFolderPathW( NULL, CSIDL_DESKTOPDIRECTORY, NULL, 0, desk )))
		wcscpy( desk, g_root );
	GetLocalTime( &t );
	swprintf( zipath, MAX_PATH * 2, L"%ls\\csops-logs-%04d%02d%02d-%02d%02d.zip", desk, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute );
	if( !( z.f = _wfopen( zipath, L"wb" )))
	{
		MessageBoxW( g_wnd, T( L"Could not create the file on the desktop." ), L"CS:OPS", MB_ICONERROR );
		return;
	}

	if( rtl ) rtl( &ov );
	char ver[80];
	EnterCriticalSection( &ui.cs );
	WideCharToMultiByte( CP_UTF8, 0, ui.version, -1, ver, sizeof( ver ), NULL, NULL );
	LeaveCriticalSection( &ui.cs );
	snprintf( info, sizeof( info ),
		"CS:OPS - report\r\nlauncher: %ls\r\nclient: %s\r\nWindows: %lu.%lu build %lu\r\ndate: %04d-%02d-%02d %02d:%02d\r\n"
		"game running: %s\r\nbroker running: %s\r\nsteam running: %s\r\n",
		LAUNCHER_VERSION, ver, ov.dwMajorVersion, ov.dwMinorVersion, ov.dwBuildNumber,
		t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute,
		ProcessRunning( L"xash3d.exe", 0 ) ? "yes" : "no", ProcessRunning( L"steam-broker.exe", 0 ) ? "yes" : "no",
		ProcessRunning( L"steam.exe", 0 ) ? "yes" : "no" );
	ZipAdd( &z, "info.txt", (const uint8_t *)info, strlen( info ));

	static const struct { const char *name; const wchar_t *rel; int root; } files[] = {
		{ "launcher.log", L"launcher.log", 1 },
		{ "steam-broker.log", L"steam-broker.log", 0 },
		{ "engine.log", L"engine.log", 0 },
		{ "cstrike/engine.log", L"cstrike\\engine.log", 0 },
		{ "ranked/history.txt", L"cstrike\\ranked\\history.txt", 0 },
		{ "ranked/active_match.txt", L"cstrike\\ranked\\active_match.txt", 0 },
		{ "ranked/hosts.txt", L"cstrike\\ranked\\hosts.txt", 0 },
		{ "ranked/current.txt", L"cstrike\\ranked\\current.txt", 0 },
		{ "cstest_version.txt", L"cstest_version.txt", 0 },
	};
	for( size_t i = 0; i < sizeof( files ) / sizeof( files[0] ); i++ )
	{
		swprintf( p, MAX_PATH * 2, L"%ls\\%ls", files[i].root ? g_root : g_game, files[i].rel );
		ZipAddFile( &z, files[i].name, p, 4u * 1024 * 1024 );
	}
	ZipClose( &z );
	LogLine( L"logs: %ls", zipath );

	wchar_t args[MAX_PATH * 2 + 16];
	swprintf( args, MAX_PATH * 2 + 16, L"/select,\"%ls\"", zipath );
	ShellExecuteW( NULL, L"open", L"explorer.exe", args, NULL, SW_SHOWNORMAL );
	SetStatus( ui.state == ST_BUSY ? ST_BUSY : ui.state, ui.progress, L"Logs saved to your desktop.", L"Post the .zip in #bug-reports on our Discord (or a GitHub issue) and describe the problem." );
}

/* ======================================================================= */
/* rules window                                                            */
/* ======================================================================= */
static const wchar_t RULES_TEXT[] =
	L"BETA RULES - COUNTER-STRIKE: ONE POINT SIX (CS:OPS)\r\n"
	L"Fan project, not affiliated with Valve. Requires Counter-Strike on Steam.\r\n"
	L"\r\n"
	L"Fair play\r\n"
	L"- No cheats, no scripts, no third-party program that gives an advantage.\r\n"
	L"- Respect the other players: no insults, no sabotaging your own team.\r\n"
	L"- This is a beta: if something breaks, click \"Bug report logs\" and post the file in #bug-reports on our Discord.\r\n"
	L"\r\n"
	L"Ranked matches (RANKED tab)\r\n"
	L"- 5 versus 5, MR12 format: the first team to win 13 rounds wins (24 rounds at most).\r\n"
	L"- Official maps: Dust II, Inferno, Nuke, Train, Cobblestone, Aztec. Tick the ones you want to play.\r\n"
	L"- When a match is found, you have 20 seconds to accept it.\r\n"
	L"- The host is the player with the best connection for everyone; teams are balanced automatically by ELO.\r\n"
	L"- A warmup comes before the match; it starts when everyone is in (3 minutes at most).\r\n"
	L"- Admin commands and cheats are blocked during a ranked match.\r\n"
	L"\r\n"
	L"Party\r\n"
	L"- Invite your Steam friends from the PARTY panel (they must have the game open).\r\n"
	L"- The party leader starts the search; a party always plays on the same team.\r\n"
	L"\r\n"
	L"Disconnections and abandons\r\n"
	L"- If you lose your connection or leave a match, you have 5 minutes to come back (RECONNECT button), even after a restart.\r\n"
	L"- After that, it is an abandon: a loss and an ELO penalty.\r\n"
	L"- If the host leaves, the match is cancelled with no penalty for the other players (small ELO compensation).\r\n"
	L"- A host who abandons loses the ELO of an abandon and gets a lower hosting priority; every full match played slowly removes this penalty.\r\n"
	L"\r\n"
	L"Ranking\r\n"
	L"- 5 placement matches, then a rank based on your ELO.\r\n"
	L"- The ranking is stored on your PC and signed: a hand-edited history is ignored.\r\n"
	L"\r\n"
	L"Community: https://discord.gg/crHBr2Bgfw\r\n";

static const wchar_t RULES_TEXT_FR[] =
	L"RÈGLES DE LA BÊTA - COUNTER-STRIKE: ONE POINT SIX (CS:OPS)\r\n"
	L"Projet de fans, sans lien avec Valve. Nécessite Counter-Strike sur Steam.\r\n"
	L"\r\n"
	L"Fair-play\r\n"
	L"- Pas de triche, pas de scripts, aucun programme tiers qui donne un avantage.\r\n"
	L"- Respectez les autres joueurs : pas d'insultes, pas de sabotage de votre propre équipe.\r\n"
	L"- C'est une bêta : si quelque chose ne marche pas, cliquez sur « Logs pour signaler un bug » et postez le fichier dans #bug-reports sur notre Discord.\r\n"
	L"\r\n"
	L"Matchs classés (onglet CLASSÉ)\r\n"
	L"- 5 contre 5, format MR12 : la première équipe à gagner 13 manches l'emporte (24 manches au maximum).\r\n"
	L"- Cartes officielles : Dust II, Inferno, Nuke, Train, Cobblestone, Aztec. Cochez celles que vous voulez jouer.\r\n"
	L"- Quand un match est trouvé, vous avez 20 secondes pour l'accepter.\r\n"
	L"- L'hôte est le joueur qui a la meilleure connexion pour tous ; les équipes sont équilibrées automatiquement selon l'ELO.\r\n"
	L"- Un échauffement précède le match ; il commence quand tout le monde est là (3 minutes au maximum).\r\n"
	L"- Les commandes d'administration et la triche sont bloquées pendant un match classé.\r\n"
	L"\r\n"
	L"Groupe\r\n"
	L"- Invitez vos amis Steam depuis le panneau GROUPE (ils doivent avoir le jeu ouvert).\r\n"
	L"- Le chef du groupe lance la recherche ; un groupe joue toujours dans la même équipe.\r\n"
	L"\r\n"
	L"Déconnexions et abandons\r\n"
	L"- Si vous perdez la connexion ou quittez un match, vous avez 5 minutes pour revenir (bouton RECONNEXION), même après un redémarrage.\r\n"
	L"- Passé ce délai, c'est un abandon : une défaite et une pénalité d'ELO.\r\n"
	L"- Si l'hôte part, le match est annulé sans pénalité pour les autres joueurs (petite compensation d'ELO).\r\n"
	L"- Un hôte qui abandonne perd l'ELO d'un abandon et devient moins prioritaire pour héberger ; chaque match joué en entier retire peu à peu cette pénalité.\r\n"
	L"\r\n"
	L"Classement\r\n"
	L"- 5 matchs de placement, puis un rang selon votre ELO.\r\n"
	L"- Le classement est stocké sur votre PC et signé : un historique modifié à la main est ignoré.\r\n"
	L"\r\n"
	L"Communauté : https://discord.gg/crHBr2Bgfw\r\n";

static HFONT g_fontRules;

static LRESULT CALLBACK RulesProc( HWND h, UINT msg, WPARAM wp, LPARAM lp )
{
	static HBRUSH bg;
	switch( msg )
	{
	case WM_CREATE:
	{
		RECT rc;
		GetClientRect( h, &rc );
		HWND e = CreateWindowExW( 0, L"EDIT", g_fr ? RULES_TEXT_FR : RULES_TEXT, WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
			16, 16, rc.right - 32, rc.bottom - 32, h, (HMENU)1, NULL, NULL );
		SendMessageW( e, WM_SETFONT, (WPARAM)g_fontRules, TRUE );
		SendMessageW( e, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM( 8, 8 ));
		if( !bg ) bg = CreateSolidBrush( RGB( 21, 31, 42 ));
		return 0;
	}
	case WM_SIZE:
		MoveWindow( GetDlgItem( h, 1 ), 16, 16, LOWORD( lp ) - 32, HIWORD( lp ) - 32, TRUE );
		return 0;
	case WM_CTLCOLORSTATIC:
	case WM_CTLCOLOREDIT:
		SetTextColor( (HDC)wp, RGB( 231, 235, 239 ));
		SetBkColor( (HDC)wp, RGB( 21, 31, 42 ));
		return (LRESULT)bg;
	case WM_ERASEBKGND:
	{
		RECT rc;
		HBRUSH b = CreateSolidBrush( RGB( 11, 17, 25 ));
		GetClientRect( h, &rc );
		FillRect( (HDC)wp, &rc, b );
		DeleteObject( b );
		return 1;
	}
	}
	return DefWindowProcW( h, msg, wp, lp );
}

/* ======================================================================= */
/* main window                                                             */
/* ======================================================================= */
static float g_scale = 1.0f;
#define S( x ) ( (int)(( x ) * g_scale + 0.5f ))

enum { B_PLAY, B_DISCORD, B_RULES, B_LOGS, B_FOLDER, B_CLEAN, B_CHECK, B_COUNT };
static RECT g_btn[B_COUNT];
static int g_hot = -1, g_down = -1;
static RECT g_flag[2]; /* EN, FR language flags in the top bar */
#define B_FLAG_EN 100
#define B_FLAG_FR 101
static HFONT g_fTitle, g_fSub, g_fBody, g_fBtn, g_fPlay, g_fSmall;

#define C_BG      RGB( 11, 17, 25 )
#define C_PANEL   RGB( 21, 31, 42 )
#define C_SURFACE RGB( 32, 42, 53 )
#define C_HOT     RGB( 45, 60, 75 )
#define C_ACCENT  RGB( 229, 163, 43 )
#define C_ACCHOT  RGB( 240, 184, 74 )
#define C_TEXT    RGB( 231, 235, 239 )
#define C_MUTED   RGB( 184, 194, 206 )
#define C_DIS     RGB( 119, 132, 146 )
#define C_ERR     RGB( 217, 107, 97 )
#define C_OK      RGB( 119, 198, 138 )

static void Layout( void )
{
	SetRect( &g_flag[0], S( 766 ), S( 58 ), S( 794 ), S( 75 ));
	SetRect( &g_flag[1], S( 802 ), S( 58 ), S( 830 ), S( 75 ));
	SetRect( &g_btn[B_PLAY], S( 560 ), S( 150 ), S( 830 ), S( 232 ));
	for( int i = B_DISCORD; i < B_COUNT; i++ )
		SetRect( &g_btn[i], S( 560 ), S( 244 + ( i - B_DISCORD ) * 34 ), S( 830 ), S( 274 + ( i - B_DISCORD ) * 34 ));
}

static HFONT MakeFont( int px, int weight )
{
	return CreateFontW( -S( px ), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI" );
}

/* release notes panel: scrolled by the wheel or its scroll bar when the notes are longer than the panel */
static int g_notesDrag = 0, g_notesDragY0, g_notesDragS0;
static RECT g_notesBar; /* scroll bar track, client coordinates (empty when not needed) */

static void NotesClamp( void )
{
	int m = g_notesH - g_notesView;
	if( g_notesScroll > m ) g_notesScroll = m;
	if( g_notesScroll < 0 ) g_notesScroll = 0;
}

static void Fill( HDC dc, int x, int y, int w, int h, COLORREF c )
{
	RECT r = { x, y, x + w, y + h };
	HBRUSH b = CreateSolidBrush( c );
	FillRect( dc, &r, b );
	DeleteObject( b );
}

static void Text( HDC dc, HFONT f, COLORREF c, RECT r, const wchar_t *s, UINT fmt )
{
	SelectObject( dc, f );
	SetTextColor( dc, c );
	DrawTextW( dc, s, -1, &r, fmt | DT_NOPREFIX );
}

static int ButtonEnabled( int b )
{
	int en;
	if( b == B_FLAG_EN || b == B_FLAG_FR )
		return 1;
	EnterCriticalSection( &ui.cs );
	if( b == B_PLAY )
		en = ui.state == ST_NEED_HL || ( ui.state != ST_BUSY && ui.playable );
	else if( b == B_CHECK || b == B_CLEAN )
		en = ui.state != ST_BUSY;
	else
		en = 1;
	LeaveCriticalSection( &ui.cs );
	return en;
}

static void DrawFlag( HDC dc, RECT r, int fr, int selected, int hot )
{
	int w = r.right - r.left, h = r.bottom - r.top;
	if( fr )
	{
		Fill( dc, r.left, r.top, w / 3, h, RGB( 0, 85, 164 ));
		Fill( dc, r.left + w / 3, r.top, w - 2 * ( w / 3 ), h, RGB( 255, 255, 255 ));
		Fill( dc, r.right - w / 3, r.top, w / 3, h, RGB( 239, 65, 53 ));
	}
	else
	{
		/* simplified Union Jack */
		HRGN clip = CreateRectRgn( r.left, r.top, r.right, r.bottom );
		SelectClipRgn( dc, clip );
		Fill( dc, r.left, r.top, w, h, RGB( 1, 33, 105 ));
		int t = h / 5 > 1 ? h / 5 : 2;
		HPEN pw = CreatePen( PS_SOLID, t + 1, RGB( 255, 255, 255 )), pr = CreatePen( PS_SOLID, ( t + 1 ) / 2, RGB( 200, 16, 46 ));
		HGDIOBJ op = SelectObject( dc, pw );
		MoveToEx( dc, r.left, r.top, NULL ); LineTo( dc, r.right, r.bottom );
		MoveToEx( dc, r.left, r.bottom, NULL ); LineTo( dc, r.right, r.top );
		SelectObject( dc, pr );
		MoveToEx( dc, r.left, r.top, NULL ); LineTo( dc, r.right, r.bottom );
		MoveToEx( dc, r.left, r.bottom, NULL ); LineTo( dc, r.right, r.top );
		SelectObject( dc, op );
		DeleteObject( pw ); DeleteObject( pr );
		Fill( dc, r.left + w / 2 - t, r.top, 2 * t, h, RGB( 255, 255, 255 ));
		Fill( dc, r.left, r.top + h / 2 - t, w, 2 * t, RGB( 255, 255, 255 ));
		Fill( dc, r.left + w / 2 - t / 2, r.top, t, h, RGB( 200, 16, 46 ));
		Fill( dc, r.left, r.top + h / 2 - t / 2, w, t, RGB( 200, 16, 46 ));
		SelectClipRgn( dc, NULL );
		DeleteObject( clip );
	}
	if( selected )
	{
		Fill( dc, r.left, r.bottom + S( 2 ), w, S( 2 ), C_ACCENT );
	}
	else if( !hot )
	{
		/* dim the flag that is not selected */
		BLENDFUNCTION bf = { AC_SRC_OVER, 0, 150, 0 };
		HDC mdc = CreateCompatibleDC( dc );
		HBITMAP mb = CreateCompatibleBitmap( dc, 1, 1 );
		HGDIOBJ ob = SelectObject( mdc, mb );
		SetPixel( mdc, 0, 0, C_BG );
		AlphaBlend( dc, r.left, r.top, w, h, mdc, 0, 0, 1, 1, bf );
		SelectObject( mdc, ob );
		DeleteObject( mb );
		DeleteDC( mdc );
	}
}

static void Paint( HWND h )
{
	PAINTSTRUCT ps;
	HDC wdc = BeginPaint( h, &ps );
	RECT rc;
	GetClientRect( h, &rc );
	HDC dc = CreateCompatibleDC( wdc );
	HBITMAP bmp = CreateCompatibleBitmap( wdc, rc.right, rc.bottom );
	HGDIOBJ oldbmp = SelectObject( dc, bmp );
	SetBkMode( dc, TRANSPARENT );

	EnterCriticalSection( &ui.cs );
	lstate_t st = ui.state;
	int prog = ui.progress, playable = ui.playable;
	wchar_t status[300], detail[300], version[80], notes[6000];
	wcscpy( status, ui.status ); wcscpy( detail, ui.detail ); wcscpy( version, ui.version ); wcscpy( notes, ui.notes );
	LeaveCriticalSection( &ui.cs );

	Fill( dc, 0, 0, rc.right, rc.bottom, C_BG );
	/* top bar */
	Fill( dc, 0, 0, rc.right, S( 84 ), RGB( 8, 12, 18 ));
	Fill( dc, 0, S( 84 ), rc.right, 1, RGB( 48, 60, 72 ));
	Text( dc, g_fTitle, C_TEXT, (RECT){ S( 36 ), S( 14 ), S( 500 ), S( 56 ) }, L"COUNTER-STRIKE", DT_LEFT | DT_VCENTER | DT_SINGLELINE );
	Text( dc, g_fSub, C_ACCENT, (RECT){ S( 38 ), S( 52 ), S( 500 ), S( 74 ) }, L"ONE POINT SIX  ·  BETA", DT_LEFT | DT_VCENTER | DT_SINGLELINE );
	{
		wchar_t v[160];
		swprintf( v, 160, L"Client %ls  ·  launcher %ls", version, LAUNCHER_VERSION );
		Text( dc, g_fSmall, C_DIS, (RECT){ S( 400 ), S( 22 ), S( 830 ), S( 48 ) }, v, DT_RIGHT | DT_VCENTER | DT_SINGLELINE );
	}
	DrawFlag( dc, g_flag[0], 0, !g_fr, g_hot == B_FLAG_EN );
	DrawFlag( dc, g_flag[1], 1, g_fr, g_hot == B_FLAG_FR );

	/* notes panel */
	Fill( dc, S( 36 ), S( 110 ), S( 500 ), S( 328 ), C_PANEL );
	Fill( dc, S( 36 ), S( 110 ), S( 500 ), S( 2 ), C_ACCENT );
	Text( dc, g_fSmall, C_MUTED, (RECT){ S( 56 ), S( 122 ), S( 520 ), S( 146 ) }, T( L"WHAT'S NEW" ), DT_LEFT | DT_SINGLELINE );
	{
		const wchar_t *nt = notes[0] ? notes : T( L"Release notes will show up here after the first update." );
		RECT area = { S( 56 ), S( 152 ), S( 506 ), S( 428 ) };
		RECT calc = { 0, 0, area.right - area.left, 0 };
		SelectObject( dc, g_fBody );
		DrawTextW( dc, nt, -1, &calc, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX | DT_CALCRECT );
		g_notesH = calc.bottom;
		g_notesView = area.bottom - area.top;
		NotesClamp( );

		int saved = SaveDC( dc );
		IntersectClipRect( dc, area.left, area.top, area.right, area.bottom );
		Text( dc, g_fBody, C_TEXT, (RECT){ area.left, area.top - g_notesScroll, area.right, area.top - g_notesScroll + g_notesH + S( 4 ) }, nt, DT_LEFT | DT_WORDBREAK );
		RestoreDC( dc, saved );

		if( g_notesH > g_notesView )
		{
			g_notesBar = (RECT){ S( 516 ), area.top, S( 520 ), area.bottom };
			const int th = area.bottom - area.top;
			int kh = th * g_notesView / g_notesH;
			if( kh < S( 30 )) kh = S( 30 );
			const int ky = area.top + ( th - kh ) * g_notesScroll / ( g_notesH - g_notesView );
			Fill( dc, g_notesBar.left, area.top, S( 4 ), th, RGB( 44, 54, 66 ));
			Fill( dc, g_notesBar.left, ky, S( 4 ), kh, g_notesDrag ? C_TEXT : C_ACCENT );
		}
		else
			SetRectEmpty( &g_notesBar );
	}

	/* buttons */
	static const wchar_t *labels[B_COUNT] = { L"PLAY", L"Join our Discord", L"Rules", L"Bug report logs", L"Game folder", L"Clean downloaded content", L"Check for updates" };
	for( int i = 0; i < B_COUNT; i++ )
	{
		RECT r = g_btn[i];
		int en = ButtonEnabled( i ), hot = en && g_hot == i;
		if( i == B_PLAY )
		{
			const wchar_t *lab = T( st == ST_NEED_HL ? L"SELECT HALF-LIFE" : ( st == ST_BUSY ? L"PLEASE WAIT..." : labels[i] ));
			Fill( dc, r.left, r.top, r.right - r.left, r.bottom - r.top, !en ? RGB( 74, 79, 87 ) : ( hot ? C_ACCHOT : C_ACCENT ));
			Text( dc, st == ST_NEED_HL ? g_fBtn : g_fPlay, RGB( 16, 19, 24 ), r, lab, DT_CENTER | DT_VCENTER | DT_SINGLELINE );
			(void)playable;
		}
		else
		{
			if( i == B_DISCORD )
				Fill( dc, r.left, r.top, r.right - r.left, r.bottom - r.top, hot ? RGB( 120, 132, 245 ) : RGB( 88, 101, 242 ));
			else
				Fill( dc, r.left, r.top, r.right - r.left, r.bottom - r.top, hot ? C_HOT : C_SURFACE );
			if( hot && i != B_DISCORD ) Fill( dc, r.left, r.top, S( 4 ), r.bottom - r.top, C_ACCENT );
			RECT t = r; t.left += S( 18 );
			Text( dc, g_fBtn, en ? C_TEXT : C_DIS, t, T( labels[i] ), DT_LEFT | DT_VCENTER | DT_SINGLELINE );
		}
	}

	/* status + progress */
	Fill( dc, S( 36 ), S( 456 ), S( 794 ), 1, RGB( 48, 60, 72 ));
	COLORREF sc = st == ST_ERROR || st == ST_NEED_HL ? C_ERR : ( st == ST_READY ? C_OK : C_TEXT );
	Text( dc, g_fBtn, sc, (RECT){ S( 36 ), S( 466 ), S( 830 ), S( 492 ) }, T( status ), DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS );
	Text( dc, g_fSmall, C_MUTED, (RECT){ S( 36 ), S( 492 ), S( 830 ), S( 514 ) }, T( detail ), DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS );
	if( prog >= 0 )
	{
		Fill( dc, S( 36 ), S( 522 ), S( 794 ), S( 6 ), C_SURFACE );
		Fill( dc, S( 36 ), S( 522 ), S( 794 ) * ( prog > 1000 ? 1000 : prog ) / 1000, S( 6 ), C_ACCENT );
	}

	BitBlt( wdc, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY );
	SelectObject( dc, oldbmp );
	DeleteObject( bmp );
	DeleteDC( dc );
	EndPaint( h, &ps );
}

static void OpenRules( void )
{
	static HWND rules;
	if( rules && IsWindow( rules ))
	{
		SetForegroundWindow( rules );
		return;
	}
	RECT pr;
	int w = S( 720 ), hh = S( 620 );
	GetWindowRect( g_wnd, &pr );
	int x = ( pr.left + pr.right - w ) / 2, y = ( pr.top + pr.bottom - hh ) / 2;
	if( y < 0 ) y = 0;
	rules = CreateWindowExW( 0, L"CSTestRules", T( L"CS:OPS - Beta rules" ), WS_OVERLAPPEDWINDOW | WS_VISIBLE,
		x, y, w, hh, g_wnd, NULL, GetModuleHandleW( NULL ), NULL );
}

static void ChooseHalfLife( void )
{
	BROWSEINFOW bi = { 0 };
	wchar_t path[MAX_PATH];
	bi.hwndOwner = g_wnd;
	bi.lpszTitle = T( L"Select your Steam Half-Life folder (it contains hl.exe, valve and cstrike)" );
	bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
	PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW( &bi );
	if( !pidl )
		return;
	if( SHGetPathFromIDListW( pidl, path ))
	{
		if( IsHalfLifeDir( path ))
		{
			wcscpy( g_hlpath, path );
			StartWorker( );
		}
		else
			MessageBoxW( g_wnd, T( L"This folder does not contain Half-Life with Counter-Strike (valve and cstrike folders)." ), L"CS:OPS", MB_ICONWARNING );
	}
	CoTaskMemFree( pidl );
}

/* ----------------------------------------------------------------------- */
/* content downloaded from community servers (game\*_downloads)            */
/* ----------------------------------------------------------------------- */
static void TreeSize( const wchar_t *dir, long long *files, long long *bytes )
{
	wchar_t pat[MAX_PATH * 2];
	WIN32_FIND_DATAW fd;
	swprintf( pat, MAX_PATH * 2, L"%ls\\*", dir );
	HANDLE h = FindFirstFileW( pat, &fd );
	if( h == INVALID_HANDLE_VALUE )
		return;
	do
	{
		wchar_t s[MAX_PATH * 2];
		if( !wcscmp( fd.cFileName, L"." ) || !wcscmp( fd.cFileName, L".." ))
			continue;
		swprintf( s, MAX_PATH * 2, L"%ls\\%ls", dir, fd.cFileName );
		if( fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY )
		{
			if( !( fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT ))
				TreeSize( s, files, bytes );
			continue;
		}
		( *files )++;
		*bytes += ( (long long)fd.nFileSizeHigh << 32 ) | fd.nFileSizeLow;
	} while( FindNextFileW( h, &fd ));
	FindClose( h );
}

/* empties "dir" (keeps the folder itself), returns the number of items that could not be removed */
static int EmptyTree( const wchar_t *dir )
{
	wchar_t pat[MAX_PATH * 2];
	WIN32_FIND_DATAW fd;
	int failed = 0;
	swprintf( pat, MAX_PATH * 2, L"%ls\\*", dir );
	HANDLE h = FindFirstFileW( pat, &fd );
	if( h == INVALID_HANDLE_VALUE )
		return 0;
	do
	{
		wchar_t s[MAX_PATH * 2];
		if( !wcscmp( fd.cFileName, L"." ) || !wcscmp( fd.cFileName, L".." ))
			continue;
		swprintf( s, MAX_PATH * 2, L"%ls\\%ls", dir, fd.cFileName );
		if( fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY )
		{
			/* never follow a link out of the folder: only remove the link itself */
			if( !( fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT ))
				failed += EmptyTree( s );
			if( !RemoveDirectoryW( s ))
				failed++;
			continue;
		}
		if( fd.dwFileAttributes & FILE_ATTRIBUTE_READONLY )
			SetFileAttributesW( s, fd.dwFileAttributes & ~FILE_ATTRIBUTE_READONLY );
		if( !DeleteFileW( s ))
			failed++;
	} while( FindNextFileW( h, &fd ));
	FindClose( h );
	return failed;
}

static void CleanDownloads( void )
{
	wchar_t pat[MAX_PATH], dirs[16][MAX_PATH];
	WIN32_FIND_DATAW fd;
	int ndirs = 0;
	long long files = 0, bytes = 0;

	if( !GameInstalled( ))
	{
		MessageBoxW( g_wnd, T( L"The game is not installed yet." ), L"CS:OPS", MB_ICONINFORMATION );
		return;
	}
	if( ProcessRunning( L"xash3d.exe", 0 ))
	{
		MessageBoxW( g_wnd, T( L"Close the game first, then try again." ), L"CS:OPS", MB_ICONWARNING );
		return;
	}

	swprintf( pat, MAX_PATH, L"%ls\\*_downloads", g_game );
	HANDLE h = FindFirstFileW( pat, &fd );
	if( h != INVALID_HANDLE_VALUE )
	{
		do
		{
			if(( fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ) && !( fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT )
				&& IsDownloadsDir( fd.cFileName ) && ndirs < 16 )
			{
				swprintf( dirs[ndirs], MAX_PATH, L"%ls\\%ls", g_game, fd.cFileName );
				TreeSize( dirs[ndirs], &files, &bytes );
				ndirs++;
			}
		} while( FindNextFileW( h, &fd ));
		FindClose( h );
	}

	if( !files )
	{
		MessageBoxW( g_wnd, T( L"There is no downloaded content to clean." ), L"CS:OPS", MB_ICONINFORMATION );
		return;
	}

	wchar_t q[400];
	swprintf( q, 400, T( L"Delete %lld file(s) (%.1f MB) downloaded from community servers?\n\n"
		L"Maps, models, sounds and sprays from servers you joined. They will be downloaded again when you join a server that uses them." ),
		files, bytes / 1048576.0 );
	if( MessageBoxW( g_wnd, q, T( L"Clean downloaded content" ), MB_ICONQUESTION | MB_YESNO | MB_DEFBUTTON2 ) != IDYES )
		return;

	HCURSOR old = SetCursor( LoadCursor( NULL, IDC_WAIT ));
	int failed = 0;
	for( int i = 0; i < ndirs; i++ )
		failed += EmptyTree( dirs[i] );
	swprintf( pat, MAX_PATH, L"%ls\\cstrike_downloads", g_game );
	CreateDirectoryW( pat, NULL );
	SetCursor( old );

	LogLine( L"clean downloads: %lld files, %.1f MB, %d not removed", files, bytes / 1048576.0, failed );
	if( failed )
		swprintf( q, 400, T( L"Done, but %d item(s) could not be removed (in use or protected)." ), failed );
	else
		swprintf( q, 400, T( L"Done: %.1f MB freed." ), bytes / 1048576.0 );
	MessageBoxW( g_wnd, q, L"CS:OPS", failed ? MB_ICONWARNING : MB_ICONINFORMATION );
}

static void Click( int b )
{
	switch( b )
	{
	case B_PLAY:
		if( ui.state == ST_NEED_HL )
			ChooseHalfLife( );
		else if( Play( ))
		{
			SetStatus( ST_READY, -1, L"Starting the game...", NULL );
			SetTimer( g_wnd, 1, 2500, NULL ); /* then close the launcher */
		}
		break;
	case B_RULES:
		OpenRules( );
		break;
	case B_LOGS:
		CollectLogs( );
		break;
	case B_FOLDER:
		CreateDirectoryW( g_game, NULL );
		ShellExecuteW( NULL, L"open", g_game, NULL, NULL, SW_SHOWNORMAL );
		break;
	case B_DISCORD:
		ShellExecuteW( NULL, L"open", DISCORD_URL, NULL, NULL, SW_SHOWNORMAL );
		break;
	case B_CLEAN:
		CleanDownloads( );
		break;
	case B_CHECK:
		StartWorker( );
		break;
	case B_FLAG_EN:
	case B_FLAG_FR:
		if( g_fr != ( b == B_FLAG_FR ))
		{
			g_fr = b == B_FLAG_FR;
			SaveLanguage( );
			LogLine( L"language: %ls", g_fr ? L"french" : L"english" );
			ApplyNotesLanguage( );
			RefreshWhatsNew( );
			if( ButtonEnabled( B_CHECK ))
				StartWorker( ); /* the status line is rebuilt in the new language */
			InvalidateRect( g_wnd, NULL, FALSE );
		}
		break;
	}
}

static int HitTest( int x, int y )
{
	POINT p = { x, y };
	if( PtInRect( &g_flag[0], p )) return B_FLAG_EN;
	if( PtInRect( &g_flag[1], p )) return B_FLAG_FR;
	for( int i = 0; i < B_COUNT; i++ )
		if( PtInRect( &g_btn[i], p ))
			return i;
	return -1;
}

static LRESULT CALLBACK WndProc( HWND h, UINT msg, WPARAM wp, LPARAM lp )
{
	switch( msg )
	{
	case WM_APP_REFRESH:
		InvalidateRect( h, NULL, FALSE );
		return 0;
	case WM_PAINT:
		Paint( h );
		return 0;
	case WM_ERASEBKGND:
		return 1;
	case WM_MOUSEWHEEL:
		if( g_notesH > g_notesView )
		{
			g_notesScroll -= GET_WHEEL_DELTA_WPARAM( wp ) * S( 60 ) / WHEEL_DELTA;
			NotesClamp( );
			InvalidateRect( h, NULL, FALSE );
		}
		return 0;
	case WM_MOUSEMOVE:
	{
		if( g_notesDrag )
		{
			const int th = g_notesBar.bottom - g_notesBar.top;
			int kh = th * g_notesView / ( g_notesH ? g_notesH : 1 );
			if( kh < S( 30 )) kh = S( 30 );
			if( th > kh )
				g_notesScroll = g_notesDragS0 + ( (short)HIWORD( lp ) - g_notesDragY0 ) * ( g_notesH - g_notesView ) / ( th - kh );
			NotesClamp( );
			InvalidateRect( h, NULL, FALSE );
			return 0;
		}
		int hot = HitTest( (short)LOWORD( lp ), (short)HIWORD( lp ));
		if( hot != g_hot )
		{
			TRACKMOUSEEVENT t = { sizeof( t ), TME_LEAVE, h, 0 };
			TrackMouseEvent( &t );
			g_hot = hot;
			SetCursor( LoadCursor( NULL, hot >= 0 && ButtonEnabled( hot ) ? IDC_HAND : IDC_ARROW ));
			InvalidateRect( h, NULL, FALSE );
		}
		return 0;
	}
	case WM_SETCURSOR:
		if( LOWORD( lp ) == HTCLIENT )
		{
			SetCursor( LoadCursor( NULL, g_hot >= 0 && ButtonEnabled( g_hot ) ? IDC_HAND : IDC_ARROW ));
			return TRUE;
		}
		break;
	case WM_MOUSELEAVE:
		g_hot = -1;
		InvalidateRect( h, NULL, FALSE );
		return 0;
	case WM_LBUTTONDOWN:
	{
		const int x = (short)LOWORD( lp ), y = (short)HIWORD( lp );
		if( !IsRectEmpty( &g_notesBar ) && x >= g_notesBar.left - S( 8 ) && x < g_notesBar.right + S( 8 ) && y >= g_notesBar.top && y < g_notesBar.bottom )
		{
			const int th = g_notesBar.bottom - g_notesBar.top;
			int kh = th * g_notesView / ( g_notesH ? g_notesH : 1 );
			if( kh < S( 30 )) kh = S( 30 );
			const int ky = g_notesBar.top + ( th - kh ) * g_notesScroll / ( g_notesH - g_notesView );
			if(( y < ky || y >= ky + kh ) && th > kh )
			{
				/* click on the track: jump there */
				g_notesScroll = ( y - g_notesBar.top - kh / 2 ) * ( g_notesH - g_notesView ) / ( th - kh );
				NotesClamp( );
			}
			g_notesDrag = 1;
			g_notesDragY0 = y;
			g_notesDragS0 = g_notesScroll;
			SetCapture( h );
			InvalidateRect( h, NULL, FALSE );
			return 0;
		}
		g_down = HitTest( x, y );
		return 0;
	}
	case WM_LBUTTONUP:
	{
		if( g_notesDrag )
		{
			g_notesDrag = 0;
			ReleaseCapture( );
			InvalidateRect( h, NULL, FALSE );
			return 0;
		}
		int b = HitTest( (short)LOWORD( lp ), (short)HIWORD( lp ));
		if( b >= 0 && b == g_down && ButtonEnabled( b ))
			Click( b );
		g_down = -1;
		return 0;
	}
	case WM_CAPTURECHANGED:
		if( g_notesDrag )
		{
			g_notesDrag = 0;
			InvalidateRect( h, NULL, FALSE );
		}
		return 0;
	case WM_TIMER:
		if( wp == 1 )
		{
			KillTimer( h, 1 );
			DestroyWindow( h );
		}
		return 0;
	case WM_DESTROY:
		PostQuitMessage( 0 );
		return 0;
	}
	return DefWindowProcW( h, msg, wp, lp );
}

int WINAPI wWinMain( HINSTANCE inst, HINSTANCE prev, LPWSTR cmdline, int show )
{
	(void)prev;
	MSG m;
	WNDCLASSEXW wc = { sizeof( wc ) };
	HANDLE mutex;

	SetProcessDPIAware( );
	CoInitializeEx( NULL, COINIT_APARTMENTTHREADED );
	InitializeCriticalSection( &ui.cs );

	GetModuleFileNameW( NULL, g_self, MAX_PATH );
	wcscpy( g_root, g_self );
	*wcsrchr( g_root, L'\\' ) = 0;
	swprintf( g_game, MAX_PATH, L"%ls\\game", g_root );
	LoadLanguage( );

	/* one launcher at a time (the updated one waits for the old to exit) */
	for( int i = 0; i < 50; i++ )
	{
		mutex = CreateMutexW( NULL, TRUE, L"Local\\cstest-launcher" );
		if( GetLastError( ) != ERROR_ALREADY_EXISTS )
			break;
		CloseHandle( mutex );
		mutex = NULL;
		if( !wcsstr( cmdline, L"--updated" ))
		{
			HWND other = FindWindowW( L"CSTestLauncher", NULL );
			if( other ) { ShowWindow( other, SW_RESTORE ); SetForegroundWindow( other ); }
			return 0;
		}
		Sleep( 100 );
	}
	{
		wchar_t old[MAX_PATH];
		swprintf( old, MAX_PATH, L"%ls.old", g_self );
		DeleteFileW( old );
	}
	LogLine( L"launcher %ls started (%ls)", LAUNCHER_VERSION, g_root );

	/* first start: the game is installed next to the launcher, which must be in an empty folder */
	if( !GameInstalled( ) && !RootFolderIsEmpty( ))
	{
		wchar_t msg[2048];
		swprintf( msg, 2048, T( L"CS:OPS installs the game next to CSOPS.exe, so it must be alone in an empty folder.\r\n\r\nThis folder already contains other files:\r\n%ls\r\n\r\nCreate an empty folder (for example C:\\Games\\CS-OPS), move CSOPS.exe into it, then start it from there." ), g_root );
		LogLine( L"not installed: the folder is not empty" );
		MessageBoxW( NULL, msg, T( L"Choose an empty folder" ), MB_ICONWARNING | MB_OK );
		if( mutex ) CloseHandle( mutex );
		return 0;
	}

	{
		HDC sdc = GetDC( NULL );
		g_scale = GetDeviceCaps( sdc, LOGPIXELSX ) / 96.0f;
		ReleaseDC( NULL, sdc );
	}
	g_fTitle = MakeFont( 30, FW_BOLD );
	g_fSub = MakeFont( 14, FW_SEMIBOLD );
	g_fBody = MakeFont( 16, FW_NORMAL );
	g_fBtn = MakeFont( 17, FW_SEMIBOLD );
	g_fPlay = MakeFont( 34, FW_BOLD );
	g_fSmall = MakeFont( 13, FW_NORMAL );
	g_fontRules = MakeFont( 16, FW_NORMAL );
	Layout( );

	wcscpy( ui.status, L"Starting..." );
	ui.progress = -1;
	ui.state = ST_BUSY;
	ReadInstalledVersion( );

	wc.style = CS_HREDRAW | CS_VREDRAW;
	wc.lpfnWndProc = WndProc;
	wc.hInstance = inst;
	wc.hCursor = LoadCursor( NULL, IDC_ARROW );
	wc.hIcon = LoadIconW( inst, MAKEINTRESOURCEW( 1 ));
	wc.hIconSm = wc.hIcon;
	wc.lpszClassName = L"CSTestLauncher";
	RegisterClassExW( &wc );
	wc.lpfnWndProc = RulesProc;
	wc.lpszClassName = L"CSTestRules";
	RegisterClassExW( &wc );

	RECT r = { 0, 0, S( 866 ), S( 548 ) };
	DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
	AdjustWindowRect( &r, style, FALSE );
	g_wnd = CreateWindowExW( 0, L"CSTestLauncher", L"Counter-Strike: ONE POINT SIX", style, CW_USEDEFAULT, CW_USEDEFAULT,
		r.right - r.left, r.bottom - r.top, NULL, NULL, inst, NULL );
	ShowWindow( g_wnd, show );
	UpdateWindow( g_wnd );

	StartWorker( );

	while( GetMessageW( &m, NULL, 0, 0 ) > 0 )
	{
		TranslateMessage( &m );
		DispatchMessageW( &m );
	}
	if( mutex ) CloseHandle( mutex );
	return 0;
}
