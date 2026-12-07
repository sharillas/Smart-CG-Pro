#pragma once

// Os ícones da faixa de navegação, desenhados em código (traços de uma só espessura, sem ficheiros de imagem).

#include <QIcon>

namespace ui {

enum class NavIcon { Operate, Editor, Outputs, System };

// current: a página aberta (ciano). badge: uma bolinha no canto, para dizer que há trabalho por gravar.
QIcon navIcon(NavIcon kind, bool current = false, bool badge = false);

}  // namespace ui
