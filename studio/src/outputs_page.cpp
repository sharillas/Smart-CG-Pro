#include "outputs_page.h"

#include <QHBoxLayout>
#include <QJsonObject>

#include "widgets.h"

OutputsPage::OutputsPage(EngineClient* client, QWidget* parent) : QWidget(parent), client_(client) {
  auto* root = new QVBoxLayout(this);
  root->setContentsMargins(20, 20, 20, 20);
  root->setSpacing(16);

  auto* panel = ui::panel();
  auto* layout = new QVBoxLayout(panel);
  layout->setContentsMargins(20, 18, 20, 18);
  layout->setSpacing(12);
  auto* header = new QHBoxLayout;
  header->addWidget(ui::label(QStringLiteral("Saídas pela placa gráfica"), "title"));
  header->addStretch();
  auto* refresh = new QPushButton(QStringLiteral("Atualizar ecrãs"));
  header->addWidget(refresh);
  layout->addLayout(header);
  auto* help = ui::label(QStringLiteral("Escolha o sinal de cada ecrã. Fill é a cor e Key é o recorte, para o misturador juntar os dois. "
                                        "Num ecrã que não é o principal a saída ocupa o ecrã inteiro; no principal abre numa janela, "
                                        "para não tapar este programa. A primeira saída da lista marca o ritmo dos frames."),
                         "muted");
  help->setWordWrap(true);
  layout->addWidget(help);
  displaysLayout_ = new QVBoxLayout;
  displaysLayout_->setSpacing(8);
  layout->addLayout(displaysLayout_);
  auto* actions = new QHBoxLayout;
  applyButton_ = ui::accentButton(QStringLiteral("Aplicar saídas"));
  actions->addWidget(applyButton_);
  actions->addStretch();
  layout->addLayout(actions);
  root->addWidget(panel);

  auto* activePanel = ui::panel();
  auto* activeLayout = new QVBoxLayout(activePanel);
  activeLayout->setContentsMargins(20, 18, 20, 18);
  activeLayout->addWidget(ui::label(QStringLiteral("SAÍDAS ATIVAS"), "section"));
  activeText_ = ui::label(QStringLiteral("À espera do motor."), "value");
  activeText_->setWordWrap(true);
  activeLayout->addWidget(activeText_);
  root->addWidget(activePanel);
  root->addStretch();

  connect(refresh, &QPushButton::clicked, client_, &EngineClient::requestDisplays);
  connect(applyButton_, &QPushButton::clicked, this, [this] { apply(); });
  connect(client_, &EngineClient::displaysReceived, this, [this](const QJsonArray& displays) { showDisplays(displays); });
  connect(client_, &EngineClient::stateChanged, this, [this](const QJsonObject& state) { showActive(state); });
  connect(client_, &EngineClient::outputsApplied, this, [this] {
    touched_.clear();
    Q_EMIT notice(QStringLiteral("Saídas aplicadas."));
  });
  connect(client_, &EngineClient::connectedChanged, this, [this](bool connected) {
    applyButton_->setEnabled(connected);
    if (connected) client_->requestDisplays();
    else activeText_->setText(QStringLiteral("À espera do motor."));
  });
  applyButton_->setEnabled(client_->connected());
  showDisplays(QJsonArray());
  if (client_->connected()) client_->requestDisplays();
}

void OutputsPage::showDisplays(const QJsonArray& displays) {
  // Cada ecrã mostra o que está mesmo ativo no motor, a não ser que o operador já lhe tenha mexido:
  // assim, "Aplicar saídas" nunca fecha por engano uma saída que está no ar.
  QMap<int, QString> chosen = active_;
  for (const Row& row : rows_)
    if (touched_.contains(row.display)) chosen.insert(row.display, row.content->currentData().toString());
  rows_.clear();
  ui::clearLayout(displaysLayout_);

  if (displays.isEmpty()) {
    displaysLayout_->addWidget(ui::label(QStringLiteral("Ainda não sei que ecrãs há. Carregue em \"Atualizar ecrãs\" quando o motor estiver ligado."), "muted"));
    return;
  }
  for (const auto& entry : displays) {
    const QJsonObject display = entry.toObject();
    const int index = display.value(QStringLiteral("index")).toInt();
    auto* row = new QFrame;
    row->setProperty("row", true);
    auto* rowLayout = new QHBoxLayout(row);
    rowLayout->setContentsMargins(14, 10, 10, 10);
    // O Windows arredonda para baixo as cadências de vídeo: 59 Hz é 59,94.
    const int hz = qRound(display.value(QStringLiteral("refreshHz")).toDouble());
    const QString refresh = hz == 59 ? QStringLiteral("59,94") : hz == 29 ? QStringLiteral("29,97") : hz == 23 ? QStringLiteral("23,976") : QString::number(hz);
    QString text = QStringLiteral("Ecrã %1 · %2×%3 a %4 Hz")
                       .arg(index)
                       .arg(display.value(QStringLiteral("width")).toInt())
                       .arg(display.value(QStringLiteral("height")).toInt())
                       .arg(refresh);
    if (display.value(QStringLiteral("primary")).toBool()) text += QStringLiteral(" · principal (abre em janela)");
    auto* caption = new QLabel(text);
    rowLayout->addWidget(caption, 1);
    auto* content = new QComboBox;
    content->addItem(QStringLiteral("Nada"), QString());
    content->addItem(QStringLiteral("Fill"), QStringLiteral("fill"));
    content->addItem(QStringLiteral("Fill straight"), QStringLiteral("fill-straight"));
    content->addItem(QStringLiteral("Key"), QStringLiteral("key"));
    content->setMinimumWidth(170);
    content->setCurrentIndex(qMax(0, content->findData(chosen.value(index))));
    content->setAccessibleName(QStringLiteral("Sinal do ecrã %1").arg(index));
    caption->setBuddy(content);
    connect(content, &QComboBox::activated, this, [this, index] { touched_.insert(index); });
    rowLayout->addWidget(content);
    displaysLayout_->addWidget(row);
    rows_.append({index, content});
  }
}

void OutputsPage::showActive(const QJsonObject& state) {
  QStringList lines;
  active_.clear();
  for (const auto& entry : state.value(QStringLiteral("outputs")).toArray()) {
    const QJsonObject output = entry.toObject();
    const bool lost = output.value(QStringLiteral("status")).toString() != QLatin1String("ok");
    const int display = output.value(QStringLiteral("display")).toInt();
    if (display > 0 && !lost) active_.insert(display, output.value(QStringLiteral("content")).toString());
    lines << QStringLiteral("%1 · %2%3").arg(output.value(QStringLiteral("name")).toString(), output.value(QStringLiteral("content")).toString(),
                                              lost ? QStringLiteral(" · PERDIDA: volte a aplicar as saídas") : QString());
  }
  activeText_->setText(lines.isEmpty() ? QStringLiteral("Nenhuma.") : lines.join(QStringLiteral("\n")));
  for (const Row& row : rows_)
    if (!touched_.contains(row.display)) row.content->setCurrentIndex(qMax(0, row.content->findData(active_.value(row.display))));
}

void OutputsPage::apply() {
  QJsonArray outputs;
  for (const Row& row : rows_) {
    const QString content = row.content->currentData().toString();
    if (!content.isEmpty()) outputs.append(QJsonObject{{"display", row.display}, {"content", content}});
  }
  client_->setOutputs(outputs);
}
