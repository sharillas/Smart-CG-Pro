#pragma once

#include <QApplication>
#include <QString>

// As cores do Smart CG Pro (logótipo A, ciano).
namespace theme {
inline constexpr char kBackground[] = "#2B2927";
inline constexpr char kPanel[] = "#34312E";
inline constexpr char kRaised[] = "#3E3A36";
inline constexpr char kLine[] = "#4A453F";
inline constexpr char kText[] = "#F1EEEA";
inline constexpr char kMuted[] = "#C9C3BB";
inline constexpr char kAccent[] = "#3FC1F2";
inline constexpr char kOnAccent[] = "#1E1B18";
inline constexpr char kOnAir[] = "#C4302B";

QString styleSheet();
void apply(QApplication& app);
}  // namespace theme
