#include "system_page.h"

#include <smartcg/core/version.h>

#include <QDesktopServices>
#include <QDir>
#include <QGridLayout>
#include <QLocale>
#include <QPushButton>
#include <QUrl>

#include "widgets.h"

SystemPage::SystemPage(EngineClient* client, const QString& workspace, QWidget* parent) : QWidget(parent) {
  auto* root = new QVBoxLayout(this);
  root->setContentsMargins(20, 20, 20, 20);
  root->setSpacing(16);

  auto* panel = ui::panel();
  auto* grid = new QGridLayout(panel);
  grid->setContentsMargins(20, 18, 20, 18);
  grid->setHorizontalSpacing(24);
  grid->setVerticalSpacing(10);
  grid->addWidget(ui::label(QStringLiteral("Sistema"), "title"), 0, 0, 1, 2);
  int row = 1;
  const auto add = [&](const QString& name, const QString& value) {
    grid->addWidget(ui::label(name, "muted"), row, 0);
    QLabel* label = ui::label(value, "value");
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    grid->addWidget(label, row++, 1);
    return label;
  };
  add(QStringLiteral("Versão"), QStringLiteral("Smart CG Pro " SMARTCG_VERSION));
  engine_ = add(QStringLiteral("Motor"), QStringLiteral("à espera"));
  adapter_ = add(QStringLiteral("Placa gráfica"), QStringLiteral("—"));
  resolution_ = add(QStringLiteral("Composição"), QStringLiteral("—"));
  fps_ = add(QStringLiteral("Frames por segundo"), QStringLiteral("—"));
  render_ = add(QStringLiteral("Tempo de render"), QStringLiteral("—"));
  frames_ = add(QStringLiteral("Frames entregues / perdidos"), QStringLiteral("—"));
  add(QStringLiteral("Pasta de trabalho"), QDir::toNativeSeparators(workspace));
  auto* open = new QPushButton(QStringLiteral("Abrir a pasta de trabalho"));
  grid->addWidget(open, row, 1, Qt::AlignLeft);
  grid->setColumnStretch(1, 1);
  root->addWidget(panel);
  root->addStretch();

  connect(open, &QPushButton::clicked, this, [workspace] { QDesktopServices::openUrl(QUrl::fromLocalFile(workspace)); });
  connect(client, &EngineClient::stateChanged, this, [this](const QJsonObject& state) { showState(state); });
  connect(client, &EngineClient::connectedChanged, this, [this, client](bool connected) {
    engine_->setText(connected ? QStringLiteral("ligado, na porta %1").arg(client->port()) : QStringLiteral("desligado; a tentar ligar"));
  });
}

void SystemPage::showState(const QJsonObject& state) {
  const QLocale locale(QLocale::Portuguese, QLocale::Portugal);
  const QJsonObject resolution = state.value(QStringLiteral("resolution")).toObject();
  const QJsonObject frames = state.value(QStringLiteral("frames")).toObject();
  adapter_->setText(state.value(QStringLiteral("adapter")).toString());
  resolution_->setText(QStringLiteral("%1×%2, %3 camadas")
                           .arg(resolution.value(QStringLiteral("width")).toInt())
                           .arg(resolution.value(QStringLiteral("height")).toInt())
                           .arg(state.value(QStringLiteral("maxLayers")).toInt()));
  fps_->setText(locale.toString(state.value(QStringLiteral("fps")).toDouble(), 'f', 2));
  render_->setText(QStringLiteral("%1 ms").arg(locale.toString(state.value(QStringLiteral("renderMs")).toDouble(), 'f', 2)));
  frames_->setText(QStringLiteral("%1 / %2").arg(locale.toString(frames.value(QStringLiteral("delivered")).toDouble(), 'f', 0),
                                                 locale.toString(frames.value(QStringLiteral("dropped")).toDouble(), 'f', 0)));
}
