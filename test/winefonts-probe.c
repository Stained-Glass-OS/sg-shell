/* winefonts-probe: does a program asking for a Windows font by name get a font FILE carrying that
 * name? It does what Chromium does (ledger i1134): the browser process finds the family in
 * DirectWrite's system collection, takes the font's file, and the renderer reads the family from
 * the file itself -- Blink refuses a face whose own names are not the family asked for. Also GDI:
 * CreateFont by the name selects a face whose name table says it.
 *
 *   winefonts-probe.exe [-dw] FAMILY...   prints "PASS|FAIL <family>: ..." per family, then RESULT
 *   (-dw: DirectWrite only -- with sg-shell's FontSubstitutes GDI draws "Segoe UI" with Inter itself) */
#define COBJMACROS
#include <initguid.h>
#include <windows.h>
#include <stdio.h>
#include <dwrite_3.h>

/* the family (name 1, Windows platform, English) in a name table */
static int family_from_name_table( const BYTE *p, DWORD size, WCHAR *out, int max )
{
    int i, n, strings;

    if (size < 6) return 0;
    n = (p[2] << 8) | p[3];
    strings = (p[4] << 8) | p[5];
    for (i = 0; i < n && 6 + 12 * (i + 1) <= (int)size; i++)
    {
        const BYTE *r = p + 6 + 12 * i;
        int plat = (r[0] << 8) | r[1], lang = (r[4] << 8) | r[5], id = (r[6] << 8) | r[7];
        int len = (r[8] << 8) | r[9], off = (r[10] << 8) | r[11], j;
        if (plat != 3 || id != 1 || lang != 0x409 || strings + off + len > (int)size) continue;
        for (j = 0; j < len / 2 && j < max - 1; j++)
            out[j] = (p[strings + off + 2 * j] << 8) | p[strings + off + 2 * j + 1];
        out[j] = 0;
        return 1;
    }
    return 0;
}

/* what Chromium's renderer reads: the family in the font FILE itself (its own name table, read from
 * the file's bytes -- not DirectWrite's idea of the face, which may carry an alias's name, 7006) */
static int file_family( const WCHAR *path, WCHAR *out, int max )
{
    HANDLE f = CreateFileW( path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL );
    DWORD size, got, i, ntables;
    BYTE *p;
    int ok = 0;

    if (f == INVALID_HANDLE_VALUE) return 0;
    size = GetFileSize( f, NULL );
    if (size < 12 || size > 64 << 20 || !(p = malloc( size ))) { CloseHandle( f ); return 0; }
    if (ReadFile( f, p, size, &got, NULL ) && got == size)
    {
        ntables = (p[4] << 8) | p[5];
        for (i = 0; i < ntables && 12 + 16 * (i + 1) <= size; i++)
        {
            const BYTE *t = p + 12 + 16 * i;
            DWORD off = (t[8] << 24) | (t[9] << 16) | (t[10] << 8) | t[11];
            DWORD len = (t[12] << 24) | (t[13] << 16) | (t[14] << 8) | t[15];
            if (memcmp( t, "name", 4 ) || off + len > size) continue;
            ok = family_from_name_table( p + off, len, out, max );
            break;
        }
    }
    free( p );
    CloseHandle( f );
    return ok;
}

static int check_dwrite( IDWriteFontCollection *sys, const WCHAR *family )
{
    IDWriteFontFamily *fam = NULL;
    IDWriteFont *font = NULL;
    IDWriteFontFace *face = NULL;
    IDWriteFontFile *file = NULL;
    IDWriteFontFileLoader *loader = NULL;
    IDWriteLocalFontFileLoader *local = NULL;
    const void *key;
    UINT32 keysize, count = 1, index;
    BOOL exists = FALSE;
    WCHAR path[MAX_PATH], name[256] = L"";
    int ok = 0;

    if (FAILED(IDWriteFontCollection_FindFamilyName( sys, family, &index, &exists )) || !exists)
    {
        printf( "FAIL %ls: DirectWrite: no family of that name\n", family );
        return 0;
    }
    IDWriteFontCollection_GetFontFamily( sys, index, &fam );
    IDWriteFontFamily_GetFirstMatchingFont( fam, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                            DWRITE_FONT_STYLE_NORMAL, &font );
    IDWriteFont_CreateFontFace( font, &face );
    IDWriteFontFace_GetFiles( face, &count, &file );
    IDWriteFontFile_GetReferenceKey( file, &key, &keysize );
    IDWriteFontFile_GetLoader( file, &loader );
    if (FAILED(IDWriteFontFileLoader_QueryInterface( loader, &IID_IDWriteLocalFontFileLoader, (void **)&local )) ||
        FAILED(IDWriteLocalFontFileLoader_GetFilePathFromKey( local, key, keysize, path, MAX_PATH )))
    {
        printf( "FAIL %ls: DirectWrite: the font is not a local file\n", family );
        goto done;
    }
    if (!file_family( path, name, ARRAYSIZE(name) ))
    {
        printf( "FAIL %ls: DirectWrite: cannot read the name table of %ls\n", family, path );
        goto done;
    }
    ok = !wcscmp( name, family );
    printf( "%s %ls: DirectWrite: file %ls says family \"%ls\"\n", ok ? "PASS" : "FAIL", family, path, name );
done:
    if (local) IDWriteLocalFontFileLoader_Release( local );
    if (loader) IDWriteFontFileLoader_Release( loader );
    if (file) IDWriteFontFile_Release( file );
    if (face) IDWriteFontFace_Release( face );
    if (font) IDWriteFont_Release( font );
    if (fam) IDWriteFontFamily_Release( fam );
    return ok;
}

/* the family in the selected face's own name table */
static int name_table_family( HDC hdc, WCHAR *out, int max )
{
    DWORD size = GetFontData( hdc, 0x656d616e /* 'name' */, 0, NULL, 0 );
    BYTE *p;
    int found;

    if (size == GDI_ERROR || size < 6 || !(p = malloc( size ))) return 0;
    GetFontData( hdc, 0x656d616e, 0, p, size );
    found = family_from_name_table( p, size, out, max );
    free( p );
    return found;
}

static int check_gdi( const WCHAR *family )
{
    HDC hdc = CreateCompatibleDC( 0 );
    HFONT font = CreateFontW( -16, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, family ), old;
    WCHAR name[256] = L"";
    int ok;

    old = SelectObject( hdc, font );
    ok = name_table_family( hdc, name, ARRAYSIZE(name) ) && !wcscmp( name, family );
    printf( "%s %ls: GDI: the selected face's name table says \"%ls\"\n", ok ? "PASS" : "FAIL", family, name );
    SelectObject( hdc, old );
    DeleteObject( font );
    DeleteDC( hdc );
    return ok;
}

int wmain( int argc, WCHAR **argv )
{
    IDWriteFactory *factory;
    IDWriteFontCollection *sys;
    int i, fails = 0, gdi = 1;

    if (FAILED(DWriteCreateFactory( DWRITE_FACTORY_TYPE_SHARED, &IID_IDWriteFactory, (IUnknown **)&factory )))
    {
        printf( "FAIL no DirectWrite factory\nRESULT: FAIL\n" );
        return 1;
    }
    IDWriteFactory_GetSystemFontCollection( factory, &sys, FALSE );
    for (i = 1; i < argc; i++)
    {
        if (!wcscmp( argv[i], L"-dw" )) { gdi = 0; continue; }
        if (!check_dwrite( sys, argv[i] )) fails++;
        if (gdi && !check_gdi( argv[i] )) fails++;
    }
    printf( "RESULT: %s\n", fails ? "FAIL" : "PASS" );
    fflush( stdout );
    return fails ? 1 : 0;
}
