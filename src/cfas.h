#pragma once

#include <string>

#include "script.h"

namespace clickflow {

// Default autosave slot (%APPDATA%\ClickFlow\config.ini, CFAS encoded).
std::wstring DefaultDocumentPath();

// Writes a .cfas file: "CFAS/1" header, UTF-8 with BOM, CRLF, atomic replace.
bool SaveDocumentFile(const std::wstring& path, const ScriptDocument& doc, std::wstring* error = nullptr);

// Loads a .cfas file. Legacy `version=1` config.ini files are accepted too and
// imported as a linear script (the file name stem becomes the document name).
bool LoadDocumentFile(const std::wstring& path, ScriptDocument& doc, std::wstring* error = nullptr);

// Imports a legacy config.ini as a linear script document.
bool LoadLegacyIniAsDocument(const std::wstring& path, ScriptDocument& doc, std::wstring* error = nullptr);

// Exports the linear steps of a document to the legacy config.ini format.
bool ExportLegacyIni(const std::wstring& path, const ScriptDocument& doc, std::wstring* error = nullptr);

}  // namespace clickflow
