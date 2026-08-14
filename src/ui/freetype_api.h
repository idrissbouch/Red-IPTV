#pragma once

// The FreeType headers shipped with the OpenOrbis toolchain keep the type
// definitions but drop the function prototypes, so the entry points used by the
// text renderer are declared here. They match upstream FreeType 2 and the
// symbols exported by libSceFreeType.
#include <ft2build.h>
#include FT_FREETYPE_H

extern "C" {

FT_Error FT_Init_FreeType(FT_Library* alibrary);
FT_Error FT_Done_FreeType(FT_Library library);

FT_Error FT_New_Face(FT_Library library, const char* filepathname, FT_Long face_index,
                     FT_Face* aface);
FT_Error FT_New_Memory_Face(FT_Library library, const FT_Byte* file_base, FT_Long file_size,
                            FT_Long face_index, FT_Face* aface);
FT_Error FT_Done_Face(FT_Face face);

FT_Error FT_Set_Pixel_Sizes(FT_Face face, FT_UInt pixel_width, FT_UInt pixel_height);
FT_Error FT_Set_Char_Size(FT_Face face, FT_F26Dot6 char_width, FT_F26Dot6 char_height,
                          FT_UInt horz_resolution, FT_UInt vert_resolution);

FT_UInt FT_Get_Char_Index(FT_Face face, FT_ULong charcode);
FT_Error FT_Load_Char(FT_Face face, FT_ULong char_code, FT_Int32 load_flags);
FT_Error FT_Load_Glyph(FT_Face face, FT_UInt glyph_index, FT_Int32 load_flags);
FT_Error FT_Render_Glyph(FT_GlyphSlot slot, FT_Render_Mode render_mode);

}  // extern "C"
