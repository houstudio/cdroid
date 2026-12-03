# java.text date formatting: DateFormat / SimpleDateFormat / DateFormatSymbols,
# locale data served by the vendored i18n engine (internal to the library).
set(CONTENT_SOURCES
    # android.content: Context family (ContextImpl/ContextWrapper/ContextThemeWrapper)
    content/contextimpl.cc
    content/contextthemewrapper.cc
    # android.content: SharedPreferences (file-backed preference store)
    content/sharedpreferences.cc
    # android.content.res: the resource stack (moved from core/)
    content/Locale.cc
    content/LocaleList.cc
    content/localedata.cc  # libcore.icu.LocaleData port (week definition)
    content/i18nbridge.cc
    content/asset.cc
    content/assetdir.cc
    content/assetmanager.cc
    # android.content: clipboard family (unwired: no Context service seam yet)
    content/clipdata.cc
    content/clipdescription.cc
    content/clipboardmanager.cc
    content/configuration.cc
    content/resources.cc
    content/resourcesimpl.cc
    content/typedarray.cc
    # android.content.res.FontResourcesParser (<font-family> xml font resources)
    content/fontresourcesparser.cc
    content/typedvalue.cc
    content/xmlblock.cc
    content/numberformat.cc   # java.text.NumberFormat face over the i18n engine
    content/decimalformatsymbols.cc # java.text.DecimalFormatSymbols (symbol face over number_data)
    content/dateformat.cc
    content/dateformatsymbols.cc
    content/simpledateformat.cc
    # java.text.BreakIterator (ubrk face) — android.view.AccessibilityIterators dep
    content/breakiterator.cc
)
