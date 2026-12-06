# Suporte opcional para placas Blackmagic DeckLink.
#
# O SDK da Blackmagic não faz parte deste repositório: descarrega-se de
# https://www.blackmagicdesign.com/developer e indica-se a pasta Win/include em SMARTCG_DECKLINK_SDK
# (variável de ambiente ou -DSMARTCG_DECKLINK_SDK=...). Sem ele compila-se tudo na mesma, sem saídas SDI.
#
# As interfaces COM são geradas aqui, na pasta de compilação, a partir do DeckLinkAPI.idl do SDK.

set(SMARTCG_DECKLINK_SDK "$ENV{SMARTCG_DECKLINK_SDK}" CACHE PATH "Pasta Win/include do SDK DeckLink da Blackmagic (opcional)")
set(SMARTCG_HAVE_DECKLINK OFF)

if(SMARTCG_DECKLINK_SDK AND EXISTS "${SMARTCG_DECKLINK_SDK}/DeckLinkAPI.idl")
  find_program(SMARTCG_MIDL midl)
  if(SMARTCG_MIDL)
    set(_decklink_dir ${CMAKE_BINARY_DIR}/decklink)
    file(MAKE_DIRECTORY ${_decklink_dir})
    add_custom_command(
      OUTPUT ${_decklink_dir}/DeckLinkAPI_h.h ${_decklink_dir}/DeckLinkAPI_i.c
      COMMAND ${SMARTCG_MIDL} /nologo /env x64 /W1 /char signed
              /out ${_decklink_dir} /h DeckLinkAPI_h.h /iid DeckLinkAPI_i.c /tlb DeckLinkAPI.tlb
              "${SMARTCG_DECKLINK_SDK}/DeckLinkAPI.idl"
      DEPENDS "${SMARTCG_DECKLINK_SDK}/DeckLinkAPI.idl"
      COMMENT "A gerar as interfaces DeckLink a partir do SDK"
      VERBATIM)
    # Os identificadores das interfaces (ficheiro gerado em C, que também compila como C++).
    set_source_files_properties(${_decklink_dir}/DeckLinkAPI_i.c PROPERTIES LANGUAGE CXX GENERATED TRUE)
    add_library(smartcg_decklink_api STATIC ${_decklink_dir}/DeckLinkAPI_i.c ${_decklink_dir}/DeckLinkAPI_h.h)
    target_include_directories(smartcg_decklink_api SYSTEM PUBLIC ${_decklink_dir})
    set(SMARTCG_HAVE_DECKLINK ON)
    message(STATUS "DeckLink: SDK em ${SMARTCG_DECKLINK_SDK}")
  else()
    message(STATUS "DeckLink: não encontrei o midl.exe; a saída SDI fica de fora")
  endif()
else()
  message(STATUS "DeckLink: SDK não encontrado; a saída SDI fica de fora (ver SMARTCG_DECKLINK_SDK)")
endif()
