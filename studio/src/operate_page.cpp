#include "operate_page.h"

#include <QDir>
#include <QHBoxLayout>
#include <QJsonObject>
#include <QPixmap>
#include <QScrollArea>
#include <QShortcut>

#include "widgets.h"

OperatePage::OperatePage(EngineClient* client, const QString& workspace, QWidget* parent) : QWidget(parent), client_(client) {
  auto* root = new QHBoxLayout(this);
  root->setContentsMargins(20, 20, 20, 20);
  root->setSpacing(16);

  // Cenas
  auto* scenesPanel = ui::panel();
  scenesPanel->setFixedWidth(240);
  auto* scenesLayout = new QVBoxLayout(scenesPanel);
  scenesLayout->setContentsMargins(14, 14, 14, 14);
  auto* scenesHeader = new QHBoxLayout;
  scenesHeader->addWidget(ui::label(QStringLiteral("CENAS"), "section"));
  scenesHeader->addStretch();
  auto* refresh = new QPushButton(QStringLiteral("Atualizar"));
  refresh->setToolTip(QStringLiteral("Voltar a ler as cenas da pasta de trabalho"));
  scenesHeader->addWidget(refresh);
  scenesLayout->addLayout(scenesHeader);
  sceneList_ = new QListWidget;
  scenesLayout->addWidget(sceneList_, 1);
  scenesEmpty_ = ui::label(QStringLiteral("Ainda não há cenas.\n\nCada cena é uma pasta com um ficheiro scene.json dentro de:\n%1")
                               .arg(QDir::toNativeSeparators(QDir(workspace).filePath(QStringLiteral("cenas")))),
                           "muted");
  scenesEmpty_->setWordWrap(true);
  scenesEmpty_->setTextInteractionFlags(Qt::TextSelectableByMouse);
  scenesEmpty_->hide();
  scenesLayout->addWidget(scenesEmpty_);
  root->addWidget(scenesPanel);

  // Cena escolhida
  auto* scenePanel = ui::panel();
  scenePanel->setMinimumWidth(320);
  auto* sceneLayout = new QVBoxLayout(scenePanel);
  sceneLayout->setContentsMargins(20, 18, 20, 18);
  sceneLayout->setSpacing(12);
  sceneTitle_ = ui::label(QStringLiteral("Escolha uma cena"), "title");
  sceneLayout->addWidget(sceneTitle_);
  sceneHint_ = ui::label(QStringLiteral("Os campos da cena aparecem aqui."), "muted");
  sceneHint_->setWordWrap(true);
  sceneLayout->addWidget(sceneHint_);
  fieldsLayout_ = new QVBoxLayout;
  fieldsLayout_->setSpacing(6);
  sceneLayout->addLayout(fieldsLayout_);

  auto* layerRow = new QHBoxLayout;
  auto* layerLabel = ui::label(QStringLiteral("Camada"));
  layer_ = new QSpinBox;
  layer_->setRange(1, 20);
  layer_->setValue(10);
  layer_->setFixedWidth(80);
  layer_->setToolTip(QStringLiteral("1 fica atrás, 20 fica à frente"));
  layerLabel->setBuddy(layer_);
  layerRow->addWidget(layerLabel);
  layerRow->addWidget(layer_);
  layerRow->addStretch();
  sceneLayout->addLayout(layerRow);
  sceneLayout->addStretch();

  takeButton_ = ui::accentButton(QStringLiteral("Pôr no ar"));
  takeButton_->setMinimumHeight(40);
  outButton_ = new QPushButton(QStringLiteral("Tirar do ar"));
  outButton_->setToolTip(QStringLiteral("Tira do ar, com a animação de saída, o que está nesta camada"));
  clearButton_ = new QPushButton(QStringLiteral("Limpar tudo"));
  clearButton_->setToolTip(QStringLiteral("Tira tudo do ar de imediato, sem animação"));
  sceneLayout->addWidget(takeButton_);
  auto* buttons = new QHBoxLayout;
  buttons->addWidget(outButton_, 1);
  buttons->addWidget(clearButton_, 1);
  sceneLayout->addLayout(buttons);
  auto* keys = ui::label(QStringLiteral("Espaço põe no ar · Esc limpa tudo"), "muted");
  keys->setAlignment(Qt::AlignCenter);
  sceneLayout->addWidget(keys);
  root->addWidget(scenePanel, 1);

  // Programa e o que está no ar
  auto* airPanel = ui::panel();
  airPanel->setFixedWidth(400);
  auto* airLayout = new QVBoxLayout(airPanel);
  airLayout->setContentsMargins(14, 14, 14, 14);
  airLayout->setSpacing(10);
  airLayout->addWidget(ui::label(QStringLiteral("PROGRAMA"), "section"));
  monitor_ = new QLabel;
  monitor_->setObjectName(QStringLiteral("monitor"));
  monitor_->setFixedSize(370, 209);
  monitor_->setAlignment(Qt::AlignCenter);
  monitor_->setText(QStringLiteral("À espera do motor"));
  airLayout->addWidget(monitor_);
  airLayout->addWidget(ui::label(QStringLiteral("NO AR"), "section"));
  auto* onAirHost = new QWidget;
  onAirLayout_ = new QVBoxLayout(onAirHost);
  onAirLayout_->setContentsMargins(0, 0, 0, 0);
  onAirLayout_->setSpacing(6);
  auto* scroll = new QScrollArea;
  scroll->setWidgetResizable(true);
  scroll->setWidget(onAirHost);
  airLayout->addWidget(scroll, 1);
  root->addWidget(airPanel);

  connect(refresh, &QPushButton::clicked, client_, &EngineClient::requestScenes);
  connect(sceneList_, &QListWidget::currentRowChanged, this, [this] { showSelectedScene(); });
  connect(takeButton_, &QPushButton::clicked, this, [this] { take(); });
  connect(outButton_, &QPushButton::clicked, this, [this] { client_->stop(layer_->value()); });
  connect(clearButton_, &QPushButton::clicked, client_, &EngineClient::clearAll);
  connect(new QShortcut(QKeySequence(Qt::Key_Space), this), &QShortcut::activated, this, [this] { take(); });
  connect(new QShortcut(QKeySequence(Qt::Key_Escape), this), &QShortcut::activated, client_, &EngineClient::clearAll);

  connect(client_, &EngineClient::scenesReceived, this, [this](const QJsonArray& scenes) { showScenes(scenes); });
  connect(client_, &EngineClient::stateChanged, this, [this](const QJsonObject& state) { showOnAir(state); });
  connect(client_, &EngineClient::programReceived, this, [this](const QImage& image) { showProgram(image); });
  connect(client_, &EngineClient::connectedChanged, this, [this](bool connected) {
    if (connected) client_->requestScenes();
    else monitor_->setText(QStringLiteral("À espera do motor"));
    updateButtons();
  });

  // O monitor de Programa atualiza-se 5 vezes por segundo.
  connect(&programTimer_, &QTimer::timeout, this, [this] {
    if (client_->connected() && isVisible()) client_->requestProgram(740);
  });
  programTimer_.start(200);

  showOnAir(QJsonObject());
  updateButtons();
  sceneList_->setFocus();
  if (client_->connected()) client_->requestScenes();
}

QString OperatePage::sceneName(const QString& id) const {
  for (const auto& scene : scenes_)
    if (scene.toObject().value(QStringLiteral("id")).toString() == id) return scene.toObject().value(QStringLiteral("name")).toString();
  return id;
}

void OperatePage::showScenes(const QJsonArray& scenes) {
  const QString selected = sceneList_->currentItem() ? sceneList_->currentItem()->data(Qt::UserRole).toString() : QString();
  scenes_ = scenes;
  sceneList_->clear();
  for (const auto& entry : scenes) {
    const QJsonObject scene = entry.toObject();
    const QString error = scene.value(QStringLiteral("error")).toString();
    auto* item = new QListWidgetItem(scene.value(QStringLiteral("name")).toString() + (error.isEmpty() ? QString() : QStringLiteral("  (com erros)")));
    item->setData(Qt::UserRole, scene.value(QStringLiteral("id")).toString());
    if (!error.isEmpty()) item->setToolTip(error);
    sceneList_->addItem(item);
    if (item->data(Qt::UserRole).toString() == selected) sceneList_->setCurrentItem(item);
  }
  sceneList_->setVisible(!scenes.isEmpty());
  scenesEmpty_->setVisible(scenes.isEmpty());
  if (!sceneList_->currentItem() && sceneList_->count() > 0) sceneList_->setCurrentRow(0);
  showSelectedScene();
  // Os nomes das cenas podem ter chegado depois do estado: refaz a lista do que está no ar.
  const QJsonArray onAir = onAir_;
  onAir_ = QJsonArray();
  ui::clearLayout(onAirLayout_);
  showOnAir(QJsonObject{{"layers", onAir}});
}

void OperatePage::showSelectedScene() {
  ui::clearLayout(fieldsLayout_);
  fieldEdits_.clear();
  const int row = sceneList_->currentRow();
  if (row < 0 || row >= scenes_.size()) {
    sceneTitle_->setText(QStringLiteral("Escolha uma cena"));
    sceneHint_->setText(QStringLiteral("Os campos da cena aparecem aqui."));
    sceneHint_->show();
    updateButtons();
    return;
  }
  const QJsonObject scene = scenes_[row].toObject();
  sceneTitle_->setText(scene.value(QStringLiteral("name")).toString());
  const QString error = scene.value(QStringLiteral("error")).toString();
  const QJsonArray fields = scene.value(QStringLiteral("fields")).toArray();
  if (!error.isEmpty()) sceneHint_->setText(QStringLiteral("Esta cena não pode ir para o ar: %1").arg(error));
  else if (fields.isEmpty()) sceneHint_->setText(QStringLiteral("Esta cena não tem campos para preencher."));
  sceneHint_->setVisible(!error.isEmpty() || fields.isEmpty());

  for (const auto& entry : fields) {
    const QJsonObject field = entry.toObject();
    auto* edit = new QLineEdit(field.value(QStringLiteral("default")).toString());
    auto* caption = ui::label(field.value(QStringLiteral("title")).toString(), "muted");
    caption->setBuddy(edit);
    fieldsLayout_->addWidget(caption);
    fieldsLayout_->addWidget(edit);
    fieldsLayout_->addSpacing(4);
    fieldEdits_.insert(field.value(QStringLiteral("id")).toString(), edit);
  }
  layer_->setValue(scene.value(QStringLiteral("defaultLayer")).toInt(10));
  updateButtons();
}

void OperatePage::updateButtons() {
  const int row = sceneList_->currentRow();
  const bool playable = row >= 0 && row < scenes_.size() && scenes_[row].toObject().value(QStringLiteral("error")).toString().isEmpty();
  takeButton_->setEnabled(client_->connected() && playable);
  outButton_->setEnabled(client_->connected());
  clearButton_->setEnabled(client_->connected());
}

void OperatePage::take() {
  if (!takeButton_->isEnabled()) return;
  const QString id = sceneList_->currentItem()->data(Qt::UserRole).toString();
  QMap<QString, QString> fields;
  for (auto it = fieldEdits_.begin(); it != fieldEdits_.end(); ++it) fields.insert(it.key(), it.value()->text());
  client_->play(id, layer_->value(), fields);
}

void OperatePage::showProgram(const QImage& image) {
  program_ = image;
  monitor_->setPixmap(QPixmap::fromImage(image).scaled(monitor_->size() - QSize(2, 2), Qt::KeepAspectRatio, Qt::SmoothTransformation));
}

void OperatePage::showOnAir(const QJsonObject& state) {
  const QJsonArray layers = state.value(QStringLiteral("layers")).toArray();
  if (layers == onAir_ && onAirLayout_->count() > 0) return;  // nada mudou: os botões ficam onde estão
  onAir_ = layers;
  ui::clearLayout(onAirLayout_);

  if (layers.isEmpty()) {
    auto* empty = ui::label(QStringLiteral("Nada no ar."), "muted");
    onAirLayout_->addWidget(empty);
    onAirLayout_->addStretch();
    return;
  }
  // A camada da frente primeiro.
  for (qsizetype i = layers.size() - 1; i >= 0; i--) {
    const QJsonObject layer = layers[i].toObject();
    const int number = layer.value(QStringLiteral("layer")).toInt();
    const bool leaving = layer.value(QStringLiteral("state")).toString() == QLatin1String("out");

    auto* row = new QFrame;
    row->setProperty("row", true);
    auto* rowLayout = new QHBoxLayout(row);
    rowLayout->setContentsMargins(10, 8, 8, 8);
    auto* tag = new QLabel(leaving ? QStringLiteral("A SAIR") : QStringLiteral("NO AR"));
    tag->setProperty("tag", leaving ? "leaving" : "onair");
    rowLayout->addWidget(tag);

    const QJsonObject fields = layer.value(QStringLiteral("fields")).toObject();
    auto* texts = new QVBoxLayout;
    texts->setSpacing(1);
    auto* title = new QLabel(QStringLiteral("Camada %1 · %2").arg(number).arg(sceneName(layer.value(QStringLiteral("scene")).toString())));
    title->setMinimumWidth(40);
    title->setToolTip(title->text());
    texts->addWidget(title);
    if (!fields.isEmpty()) {
      auto* detail = ui::label(fields.begin().value().toString(), "muted");
      detail->setMinimumWidth(40);
      detail->setToolTip(detail->text());
      texts->addWidget(detail);
    }
    rowLayout->addLayout(texts, 1);

    auto* out = new QPushButton(QStringLiteral("Tirar"));
    out->setEnabled(!leaving);
    out->setToolTip(QStringLiteral("Tirar a camada %1 do ar").arg(number));
    connect(out, &QPushButton::clicked, this, [this, number] { client_->stop(number); });
    rowLayout->addWidget(out);
    onAirLayout_->addWidget(row);
  }
  onAirLayout_->addStretch();
}
