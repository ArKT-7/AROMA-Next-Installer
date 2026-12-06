LOCAL_PATH := $(call my-dir)
include $(CLEAR_VARS)

  ## Check for 32-bit ARM NEON (excluded on arm64-v8a where NEON is baseline C intrinsics)
  AROMA_ARM_NEON      := false
  ifneq ($(TARGET_ARCH_ABI),arm64-v8a)
    ifeq ($(ARCH_ARM_HAVE_NEON),true)
      AROMA_ARM_NEON  := true
    endif
    ifeq ($(TARGET_ARCH_ABI),armeabi-v7a)
      AROMA_ARM_NEON  := true
    endif
  endif
  
  ##
  ## VERSIONING (keep in sync with src/aroma.h / build.py)
  ##
  AROMA_NAME    := AROMA-Next-Installer
  AROMA_VERSION := $(shell date +%y.%m)
  AROMA_BUILD   := $(shell date +%Y.%m.%d)
  AROMA_CN      := NextGen

  ## LOCAL PATH COPY
  AROMA_INSTALLER_LOCALPATH := $(LOCAL_PATH)
  
  ## ZLIB SOURCE FILES (zlib 1.4)
  LOCAL_SRC_FILES := 	\
    libs/zlib/adler32.c \
    libs/zlib/compress.c \
    libs/zlib/crc32.c \
    libs/zlib/deflate.c \
    libs/zlib/infback.c \
    libs/zlib/inffast.c \
    libs/zlib/inflate.c \
    libs/zlib/inftrees.c \
    libs/zlib/trees.c \
    libs/zlib/uncompr.c \
    libs/zlib/zutil.c
  
  ## PNG SOURCE FILES (libpng 1.6.59 + ARM NEON intrinsics)
  LOCAL_SRC_FILES += \
    libs/png/png.c \
    libs/png/pngerror.c \
    libs/png/pngget.c \
    libs/png/pngmem.c \
    libs/png/pngpread.c \
    libs/png/pngread.c \
    libs/png/pngrio.c \
    libs/png/pngrtran.c \
    libs/png/pngrutil.c \
    libs/png/pngset.c \
    libs/png/pngtrans.c \
    libs/png/pngwio.c \
    libs/png/pngwrite.c \
    libs/png/pngwtran.c \
    libs/png/pngwutil.c \
    libs/png/arm/arm_init.c \
    libs/png/arm/filter_neon_intrinsics.c \
    libs/png/arm/palette_neon_intrinsics.c
    
  ## MINUTF8, MINZIP & STB_VORBIS SOURCE FILES
  LOCAL_SRC_FILES += \
    libs/minutf8/minutf8.c \
    libs/minzip/DirUtil.c \
    libs/minzip/Hash.c \
    libs/minzip/Inlines.c \
    libs/minzip/SysUtil.c \
    libs/minzip/Zip.c \
    libs/stb_vorbis/stb_vorbis.c
  
  ## FREETYPE SOURCE FILES (FreeType 2.15.0)
  LOCAL_SRC_FILES += \
    libs/freetype/autofit/autofit.c \
    libs/freetype/base/ftbase.c \
    libs/freetype/base/ftbbox.c \
    libs/freetype/base/ftbitmap.c \
    libs/freetype/base/ftdebug.c \
    libs/freetype/base/ftglyph.c \
    libs/freetype/base/ftinit.c \
    libs/freetype/base/ftmm.c \
    libs/freetype/base/ftstroke.c \
    libs/freetype/base/ftsynth.c \
    libs/freetype/base/ftsystem.c \
    libs/freetype/cff/cff.c \
    libs/freetype/psaux/psaux.c \
    libs/freetype/pshinter/pshinter.c \
    libs/freetype/psnames/psnames.c \
    libs/freetype/raster/raster.c \
    libs/freetype/sfnt/sfnt.c \
    libs/freetype/smooth/smooth.c \
    libs/freetype/truetype/truetype.c
   
  ## EDIFY PARSER SOURCE FILES
  LOCAL_SRC_FILES += \
    src/edify/expr.c \
    src/edify/lex.yy.c \
    src/edify/parser.c
  
  ## AROMA CONTROLS SOURCE FILES
  LOCAL_SRC_FILES += \
    src/controls/aroma_controls.c \
    src/controls/aroma_dialogs.c \
    src/controls/aroma_appearance_ui.c \
    src/controls/aroma_control_button.c \
    src/controls/aroma_control_check.c \
    src/controls/aroma_control_checkbox.c \
    src/controls/aroma_control_menubox.c \
    src/controls/aroma_control_checkopt.c \
    src/controls/aroma_control_optbox.c \
    src/controls/aroma_control_textbox.c \
    src/controls/aroma_control_threads.c \
    src/controls/aroma_control_imgbutton.c \
    src/controls/aroma_control_slider.c
  
  ## AROMA LIBRARIES SOURCE FILES
  LOCAL_SRC_FILES += \
    src/libs/ani_json.c \
    src/libs/ani_wizard_eval.c \
    src/libs/aroma_array.c \
    src/libs/aroma_audio.c \
    src/libs/aroma_freetype.c \
    src/libs/aroma_graph.c \
    src/libs/graph_android.c \
    src/libs/graph_drm.c \
    src/libs/aroma_input.c \
    src/libs/aroma_languages.c \
    src/libs/aroma_libs.c \
    src/libs/aroma_memory.c \
    src/libs/aroma_png.c \
    src/libs/aroma_zip.c
  
  ## AROMA UI & FILEMANAGER MODULES
  LOCAL_SRC_FILES += \
    src/ui/aui_theme.c \
    src/ui/aui_props.c \
    src/ui/aui_pages.c \
    src/ui/aui_wizard.c \
    src/anf/anf_fs.c \
    src/anf/anf_rescue.c
  
  ## AROMA INSTALLER SOURCE FILES
  LOCAL_SRC_FILES += \
    src/main/aroma_ui.c \
    src/main/aroma_installer.c \
    src/main/aroma_log.c \
    src/main/aroma_settings.c \
    src/main/aroma_net.c \
    src/main/aroma_filemanager.c \
    src/main/aroma_volkey.c \
    src/main/aroma.c
  
  ## MODULE SETTINGS
  LOCAL_MODULE                  := aroma_installer
  LOCAL_MODULE_TAGS             := eng
  LOCAL_FORCE_STATIC_EXECUTABLE := true
  
  ## INCLUDES
  LOCAL_C_INCLUDES              := $(AROMA_INSTALLER_LOCALPATH)/include $(AROMA_INSTALLER_LOCALPATH)/src
  
  ## COMPILER FLAGS
  LOCAL_CFLAGS                  := -O2 -std=gnu11
  LOCAL_CFLAGS                  += -DFT2_BUILD_LIBRARY=1 -DDARWIN_NO_CARBON
  LOCAL_CFLAGS                  += -fdata-sections -ffunction-sections
  LOCAL_CFLAGS                  += -fPIC -DPIC
  LOCAL_CFLAGS                  += -D_AROMA_NODEBUG
  LOCAL_CFLAGS                  += -Wno-deprecated-non-prototype -Wno-implicit-function-declaration -Wno-int-conversion -Wno-pointer-sign -Wno-incompatible-pointer-types
#  LOCAL_CFLAGS                  += -D_AROMA_VERBOSE_INFO
  
  ## SET VERSION
  LOCAL_CFLAGS += -DAROMA_NAME="\"$(AROMA_NAME)\""
  LOCAL_CFLAGS += -DAROMA_VERSION="\"$(AROMA_VERSION)\""
  LOCAL_CFLAGS += -DAROMA_BUILD="\"$(AROMA_BUILD)\""
  LOCAL_CFLAGS += -DAROMA_BUILD_CN="\"$(AROMA_CN)\""
  
  ifeq ($(AROMA_ARM_NEON),true)
    LOCAL_ARM_NEON                := true
    LOCAL_CFLAGS                  += -mfpu=neon -D__ARM_NEON__ -D__ARM_HAVE_NEON
  endif
  ifeq ($(TARGET_ARCH_ABI),arm64-v8a)
    LOCAL_CFLAGS                  += -D__ARM_NEON__
  endif
  
  ## INCLUDED LIBRARIES (NDK links libc/libm automatically; -static + -lm via LDFLAGS/LDLIBS)
  LOCAL_LDLIBS                  := -lm
  LOCAL_LDFLAGS                 += -static -Wl,--gc-sections -Wl,-s
  
  ifeq ($(MAKECMDGOALS),$(LOCAL_MODULE))
    $(shell rm -rf $(PRODUCT_OUT)/obj/EXECUTABLES/$(LOCAL_MODULE)_intermediates)
  endif
  
  ##
  ## Remove Old Build
  ##
  ifeq ($(MAKECMDGOALS),$(LOCAL_MODULE))
    $(shell rm -rf $(PRODUCT_OUT)/obj/EXECUTABLES/$(LOCAL_MODULE)_intermediates)
  endif

include $(BUILD_EXECUTABLE)


