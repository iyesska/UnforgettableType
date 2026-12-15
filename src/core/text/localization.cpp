#include "core/text/localization.h"

#include <windows.h>

#include "core/text/format.h"

namespace ut::core {
namespace {

Language g_language = Language::System;
Language g_effective = Language::English;

void resolve_effective() {
    if (g_language == Language::English || g_language == Language::Spanish) {
        g_effective = g_language;
        return;
    }
    const LANGID langid = GetUserDefaultUILanguage();
    g_effective = PRIMARYLANGID(langid) == LANG_SPANISH ? Language::Spanish : Language::English;
}

struct Entry {
    std::wstring_view english;
    std::wstring_view spanish;
};

constexpr Entry kEntries[] = {
    // Library and sidebar.
    { L"LIBRARY", L"BIBLIOTECA" },
    { L"ACTIONS", L"ACCIONES" },
    { L"All fonts", L"Todos los tipos" },
    { L"Installed", L"Instaladas" },
    { L"Font files", L"Archivos de fuentes" },
    { L"Favorites", L"Favoritas" },
    { L"Add fonts…", L"Añadir fuentes…" },
    { L"Add folder…", L"Añadir carpeta…" },
    { L"Refresh", L"Actualizar" },
    { L"Remove", L"Quitar" },

    // Toolbar and search.
    { L"Search fonts", L"Buscar fuentes" },
    { L"Clear search", L"Borrar búsqueda" },
    { L"Sample text", L"Texto de muestra" },
    { L"Settings", L"Ajustes" },

    // Filters and states.
    { L"No fonts found", L"No se encontraron fuentes" },
    { L"Try a different search or filter.", L"Prueba otra búsqueda u otro filtro." },
    { L"No fonts in the library.", L"No hay fuentes en la biblioteca." },
    { L"Reading fonts…", L"Leyendo fuentes…" },
    { L"Windows fonts and your added files are being indexed.",
      L"Se están indexando las fuentes de Windows y tus archivos añadidos." },
    { L"Select a font to see its specimen.", L"Selecciona una fuente para ver su espécimen." },
    { L"Choose a font from the list, or add a font file to preview it without installing.",
      L"Elige una fuente de la lista o añade un archivo de fuente para verlo sin instalarlo." },
    { L"Add font files or folders to preview them without installing.",
      L"Añade archivos o carpetas de fuentes para verlos sin instalarlos." },
    { L"Preview unavailable", L"Vista previa no disponible" },
    { L"This typeface has no glyphs for the sample text.",
      L"Esta tipografía no tiene glifos para el texto de muestra." },
    { L"Text preview", L"Vista previa del texto" },
    { L"TEXT PREVIEW", L"VISTA PREVIA DEL TEXTO" },

    // Detail pane.
    { L"SIZE", L"TAMAÑO" },
    { L"STYLES", L"ESTILOS" },
    { L"ABOUT", L"INFORMACIÓN" },
    { L"VARIABLE AXES", L"EJES VARIABLES" },
    { L"Source", L"Origen" },
    { L"Foundry", L"Fundición" },
    { L"Designer", L"Diseñador" },
    { L"Version", L"Versión" },
    { L"License", L"Licencia" },
    { L"File", L"Archivo" },
    { L"Installed on this PC", L"Instalada en este equipo" },
    { L"Installed for your account", L"Instalada en tu cuenta" },
    { L"Font file", L"Archivo de fuente" },
    { L"System font", L"Fuente del sistema" },
    { L"{} px", L"{} px" },
    { L"Weight", L"Peso" },
    { L"Width", L"Ancho" },
    { L"Slant", L"Inclinación" },
    { L"Optical size", L"Tamaño óptico" },
    { L"Italic", L"Cursiva" },
    { L"Custom axis", L"Eje personalizado" },
    { L"Default", L"Predeterminado" },

    // Actions.
    { L"Install", L"Instalar" },
    { L"Uninstall", L"Desinstalar" },
    { L"Copy CSS", L"Copiar CSS" },
    { L"Reveal in Explorer", L"Mostrar en el Explorador" },
    { L"Add to favorites", L"Añadir a favoritas" },
    { L"Remove from favorites", L"Quitar de favoritas" },
    { L"Edit sample text", L"Editar texto de muestra" },

    // Counts.
    { L"{} font", L"{} fuente" },
    { L"{} fonts", L"{} fuentes" },
    { L"{} style", L"{} estilo" },
    { L"{} styles", L"{} estilos" },
    { L"{} of {}", L"{} de {}" },
    { L"{} file", L"{} archivo" },
    { L"{} files", L"{} archivos" },

    // Status messages.
    { L"Rescanning fonts…", L"Volviendo a leer las fuentes…" },
    { L"Library ready: {}", L"Biblioteca lista: {}" },
    { L"{} font file was skipped because Windows could not read it.",
      L"{} archivo de fuente se omitió porque Windows no pudo leerlo." },
    { L"{} font files were skipped because Windows could not read them.",
      L"{} archivos de fuente se omitieron porque Windows no pudo leerlos." },
    { L"Added to favorites.", L"Añadida a favoritas." },
    { L"Removed from favorites.", L"Quitada de favoritas." },
    { L"CSS copied to the clipboard.", L"CSS copiado al portapapeles." },
    { L"The CSS could not be copied to the clipboard.",
      L"No se pudo copiar el CSS al portapapeles." },
    { L"Sample text updated.", L"Texto de muestra actualizado." },
    { L"Installing {}…", L"Instalando {}…" },
    { L"Uninstalling {}…", L"Desinstalando {}…" },
    { L"{} was installed for your account.", L"{} se ha instalado en tu cuenta." },
    { L"{} was uninstalled.", L"{} se ha desinstalado." },
    { L"Nothing to add: those paths hold no TTF, OTF, TTC or OTC fonts.", L"No hay nada que añadir: esas rutas no contienen fuentes TTF, OTF, TTC ni OTC." },
    { L"Those fonts are already in your library.", L"Esas fuentes ya están en tu biblioteca." },
    { L"This font has no file on disk to show.", L"Esta fuente no tiene ningún archivo en disco que mostrar." },

    // Font operation errors.
    { L"Windows could not update the font registry ({}).",
      L"Windows no pudo actualizar el registro de fuentes ({})." },
    { L"The user fonts folder could not be created ({}).",
      L"No se pudo crear la carpeta de fuentes del usuario ({})." },
    { L"This font is already installed.", L"Esta fuente ya está instalada." },
    { L"The font file could not be read.", L"No se pudo leer el archivo de la fuente." },
    { L"The font could not be loaded by Windows.", L"Windows no pudo cargar la fuente." },
    { L"Only fonts installed for your account can be removed from this app.",
      L"Solo se pueden quitar desde esta aplicación las fuentes instaladas en tu cuenta." },
    { L"Some font files could not be deleted: {}", L"No se pudieron eliminar algunos archivos de fuente: {}" },

    // Startup errors.
    { L"Unforgettable Type could not start.", L"Unforgettable Type no pudo iniciarse." },
    { L"The window class could not be registered ({}).", L"No se pudo registrar la clase de ventana ({})." },
    { L"The main window could not be created ({}).", L"No se pudo crear la ventana principal ({})." },
    { L"The dialog window class could not be registered.", L"No se pudo registrar la clase de la ventana de diálogo." },
    { L"The dialog window could not be created.", L"No se pudo crear la ventana de diálogo." },
    { L"Direct2D could not be initialized.", L"No se pudo inicializar Direct2D." },
    { L"DirectWrite could not be initialized.", L"No se pudo inicializar DirectWrite." },
    { L"Windows Imaging Component could not be initialized.", L"No se pudo inicializar Windows Imaging Component." },
    { L"The typography system could not be initialized.", L"No se pudo inicializar el sistema tipográfico." },
    { L"The Direct2D render target could not be created.", L"No se pudo crear el destino de representación de Direct2D." },
    { L"The Windows font collection is unavailable.", L"La colección de fuentes de Windows no está disponible." },
    { L"No font collection could be loaded.", L"No se pudo cargar ninguna colección de fuentes." },

    // Dialogs.
    { L"All files", L"Todos los archivos" },
    { L"Cancel", L"Cancelar" },
    { L"Close", L"Cerrar" },
    { L"Keep", L"Conservar" },
    { L"Done", L"Listo" },
    { L"Save", L"Guardar" },
    { L"Install font", L"Instalar fuente" },
    { L"Uninstall font", L"Desinstalar fuente" },
    { L"Could not install font", L"No se pudo instalar la fuente" },
    { L"Could not uninstall font", L"No se pudo desinstalar la fuente" },
    { L"Could not add fonts", L"No se pudieron añadir fuentes" },
    { L"The font could not be saved.", L"No se pudo guardar la fuente." },
    { L"The font could not be removed.", L"No se pudo quitar la fuente." },
    { L"Install {} for your Windows account? Its font files are copied to your user fonts folder and registered under your account. Other users on this PC are not affected.", L"¿Instalar {} en tu cuenta de Windows? Sus archivos se copiarán a tu carpeta de fuentes del usuario y se registrarán en tu cuenta. Los demás usuarios de este equipo no se verán afectados." },
    { L"Only fonts installed for your account can be removed from this app later.", L"Solo las fuentes instaladas en tu cuenta se pueden quitar desde esta aplicación." },
    { L"Uninstall {} from your Windows account? Its font files are deleted from your user fonts folder and apps that use it will fall back to another typeface.", L"¿Desinstalar {} de tu cuenta de Windows? Sus archivos se eliminarán de tu carpeta de fuentes del usuario y las aplicaciones que la usen recurrirán a otro tipo de letra." },
    { L"This app cannot restore the files after deleting them.", L"Esta aplicación no puede restaurar los archivos después de eliminarlos." },
    { L"The sample text appears in every specimen.", L"El texto de muestra aparece en cada espécimen." },
    { L"Enter sample text.", L"Escribe un texto de muestra." },
    { L"Edit sample text", L"Editar texto de muestra" },
    { L"Theme", L"Tema" },
    { L"System", L"Sistema" },
    { L"Dark", L"Oscuro" },
    { L"Light", L"Claro" },
    { L"Language", L"Idioma" },
    { L"English", L"Inglés" },
    { L"Spanish", L"Español" },

    // Font styles and axes handled by DirectWrite with localized names are shown as DirectWrite
    // provides them; these keys cover axis fallback names.
    { L"Regular", L"Redonda" },
    { L"Italic style", L"Cursiva" },
};

const wchar_t* spanish_for(std::wstring_view english) {
    for (const auto& entry : kEntries) {
        if (entry.english == english) {
            return entry.spanish.data();
        }
    }
    return nullptr;
}

std::wstring replace_placeholders(std::wstring text,
                                  std::initializer_list<std::wstring_view> args) {
    std::size_t position = 0;
    for (const std::wstring_view arg : args) {
        const std::size_t found = text.find(L"{}", position);
        if (found == std::wstring::npos) {
            break;
        }
        text.replace(found, 2, arg);
        position = found + arg.size();
    }
    return text;
}

} // namespace

void set_language(Language language) {
    g_language = language;
    resolve_effective();
}

Language language_setting() {
    return g_language;
}

Language effective_language() {
    return g_effective;
}

const wchar_t* effective_locale() {
    return g_effective == Language::Spanish ? L"es-es" : L"en-us";
}

std::wstring tr(std::wstring_view english) {
    if (g_effective == Language::Spanish) {
        for (const auto& entry : kEntries) {
            if (entry.english == english) {
                return std::wstring(entry.spanish);
            }
        }
    }
    return std::wstring(english);
}

std::wstring tr(std::wstring_view english, std::initializer_list<std::wstring_view> args) {
    return replace_placeholders(tr(english), args);
}

std::wstring count_text(std::size_t count, std::wstring_view english_one,
                        std::wstring_view english_many) {
    const std::wstring number = format_uint(count);
    return replace_placeholders(tr(count == 1 ? english_one : english_many), { number });
}

} // namespace ut::core
