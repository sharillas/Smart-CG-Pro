#include "operate_page.h"

#include <QAbstractSpinBox>
#include <QApplication>
#include <QDir>
#include <QHBoxLayout>
#include <QMenu>
#include <QScrollArea>
#include <QSettings>
#include <QShortcut>

#include <utility>

#include "widgets.h"

namespace {

// Um botão que nunca fica com o foco do teclado: assim um Espaço nunca "carrega" no último botão em que se clicou.
QPushButton* button(const QString& text, const char* objectName, const QString& tip = QString()) {
  auto* b = new QPushButton(text);
  b->setObjectName(QString::fromLatin1(objectName));
  b->setFocusPolicy(Qt::NoFocus);
  if (!tip.isEmpty()) b->setToolTip(tip);
  return b;
}

QString firstText(const QJsonObject& fields) {
  for (auto it = fields.begin(); it != fields.end(); ++it)
    if (!it.value().toString().isEmpty()) return it.value().toString();
  return {};
}

}  // namespace

OperatePage::OperatePage(EngineClient* client, const QString& workspace, QWidget* parent)
    : QWidget(parent), client_(client), workspace_(workspace), settingsFile_(QDir(workspace).filePath(QStringLiteral("studio.ini"))) {
  auto* root = new QVBoxLayout(this);
  root->setContentsMargins(16, 12, 16, 16);
  root->setSpacing(12);
  buildTopBar(root);
  buildMonitors(root);
  buildBottom(root);

  // Teclas. As que escrevem (Espaço, Delete, Ctrl+Z) ficam para o campo de texto quando o foco lá está: é o
  // próprio campo que as reclama. O Esc e as teclas F chegam sempre aqui.
  const auto key = [this](const QKeySequence& sequence, auto handler) { connect(new QShortcut(sequence, this), &QShortcut::activated, this, handler); };
  key(Qt::Key_Space, [this] { take(); });
  key(Qt::SHIFT | Qt::Key_Space, [this] { out(); });
  key(Qt::Key_Escape, [this] { escape(); });
  for (int n = 1; n <= 12; n++) key(Qt::Key_F1 + (n - 1), [this, n] { toggleKey(n); });
  key(Qt::CTRL | Qt::Key_F, [this] {
    search_->setFocus();
    search_->selectAll();
  });
  key(Qt::CTRL | Qt::Key_N, [this] { showAddMenu(); });
  key(Qt::CTRL | Qt::Key_D, [this] { duplicateCurrent(); });
  key(Qt::Key_Delete, [this] { removeCurrent(); });
  key(Qt::CTRL | Qt::Key_Z, [this] { restoreRemoved(); });
  key(Qt::CTRL | Qt::Key_Return, [this] { updateOnAir(); });
  key(Qt::CTRL | Qt::Key_Enter, [this] { updateOnAir(); });
  key(Qt::ALT | Qt::Key_Up, [this] { moveCurrent(-1); });
  key(Qt::ALT | Qt::Key_Down, [this] { moveCurrent(1); });

  connect(client_, &EngineClient::rundownChanged, this, [this](const QJsonObject& rundown) { showRundown(rundown); });
  connect(client_, &EngineClient::stateChanged, this, [this](const QJsonObject& state) { showState(state); });
  connect(client_, &EngineClient::scenesReceived, this, [this](const QJsonArray& scenes) { showScenes(scenes); });
  connect(client_, &EngineClient::commandsIdle, this, [this] { syncSelection(); });
  connect(client_, &EngineClient::connectedChanged, this, [this](bool connected) {
    if (connected) {
      client_->requestScenes();  // o alinhamento não se pede: o motor envia-o a quem se liga
    } else {
      source_.open(QString());
      programView_->clearImage();
      previewView_->clearImage();
    }
    refreshButtons();
    refreshMonitors();
    refreshPreviewMessage();
  });

  editTimer_.setSingleShot(true);
  connect(&editTimer_, &QTimer::timeout, this, [this] { flushEdits(); });
  connect(&monitorTimer_, &QTimer::timeout, this, [this] { refreshMonitors(); });
  monitorTimer_.start(40);  // 25 imagens por segundo
  connect(&countdownTimer_, &QTimer::timeout, this, [this] { refreshCountdowns(); });
  countdownTimer_.start(200);

  showRundown(client_->rundown());
  showState(client_->state());
  refreshButtons();
  refreshPreviewMessage();
  list_->setFocus();
  if (client_->connected()) client_->requestScenes();
}

// Um campo com o foco avisa que a edição acabou quando é destruído, e os campos só são destruídos depois de
// tudo o que é desta página: o que estiver por enviar segue agora, e a partir daqui ninguém avisa mais nada.
OperatePage::~OperatePage() {
  flushEdits();
  const QList<QWidget*> children = findChildren<QWidget*>();
  for (QWidget* child : children) child->disconnect(this);
  list_->setModel(nullptr);
}

// ---------------------------------------------------------------------------------------------- construção

void OperatePage::buildTopBar(QVBoxLayout* root) {
  auto* bar = new QHBoxLayout;
  bar->setSpacing(12);
  projectButton_ = button(QStringLiteral("Projeto › Alinhamento"), "projectButton", QStringLiteral("Abrir outro projeto ou alinhamento"));
  connect(projectButton_, &QPushButton::clicked, this, [this] { Q_EMIT projectsRequested(); });
  bar->addWidget(projectButton_);
  infoLabel_ = ui::label(QString(), "muted");
  infoLabel_->setObjectName(QStringLiteral("infoLabel"));
  bar->addWidget(infoLabel_, 1);
  clearButton_ = button(QStringLiteral("LIMPAR TUDO · Esc"), "clearButton", QStringLiteral("Tira tudo do ar de imediato, sem animação"));
  clearButton_->setProperty("danger", true);
  connect(clearButton_, &QPushButton::clicked, client_, &EngineClient::clearAll);
  bar->addWidget(clearButton_);
  root->addLayout(bar);
}

QWidget* OperatePage::monitorColumn(const QString& title, const QString& key, MonitorView*& view) {
  auto* column = new QWidget;
  auto* layout = new QVBoxLayout(column);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(6);
  auto* header = new QHBoxLayout;
  header->addWidget(ui::label(title, "section"));
  header->addStretch();
  view = new MonitorView;
  view->setObjectName(key + QStringLiteral("Monitor"));

  QSettings settings(settingsFile_, QSettings::IniFormat);
  const QString marginsKey = QStringLiteral("operar/%1/margens").arg(key), checkerKey = QStringLiteral("operar/%1/xadrez").arg(key);
  view->setMargins(settings.value(marginsKey, false).toBool());
  view->setChecker(settings.value(checkerKey, true).toBool());

  const auto toggle = [&](const QString& text, const QString& name, const QString& tip, bool on, auto apply, const QString& settingKey) {
    auto* b = button(text, qPrintable(name), tip);
    b->setCheckable(true);
    b->setChecked(on);
    b->setProperty("toggle", true);
    MonitorView* target = view;
    const QString file = settingsFile_;
    connect(b, &QPushButton::toggled, this, [target, apply, file, settingKey](bool checked) {
      (target->*apply)(checked);
      QSettings(file, QSettings::IniFormat).setValue(settingKey, checked);
    });
    header->addWidget(b);
  };
  toggle(QStringLiteral("Margens"), key + QStringLiteral("Margins"), QStringLiteral("Margens de segurança: ação a 3,5 % e grafismo a 5 % (EBU R 95)"), view->margins(),
         &MonitorView::setMargins, marginsKey);
  toggle(QStringLiteral("Xadrez"), key + QStringLiteral("Checker"), QStringLiteral("Fundo em xadrez, para ver o que é transparente; desligado fica preto"),
         view->checker(), &MonitorView::setChecker, checkerKey);
  layout->addLayout(header);
  layout->addWidget(view, 1);
  return column;
}

void OperatePage::buildMonitors(QVBoxLayout* root) {
  auto* row = new QHBoxLayout;
  row->setSpacing(14);
  row->addWidget(monitorColumn(QStringLiteral("ANTEVISÃO"), QStringLiteral("preview"), previewView_), 1);

  auto* middle = new QVBoxLayout;
  middle->setSpacing(6);
  middle->addStretch();
  takeButton_ = button(QStringLiteral("PÔR NO AR"), "takeButton", QStringLiteral("Põe no ar o item da antevisão e passa ao seguinte"));
  takeButton_->setProperty("accent", true);
  takeButton_->setMinimumSize(132, 46);
  connect(takeButton_, &QPushButton::clicked, this, [this] { take(); });
  middle->addWidget(takeButton_);
  auto* takeKey = ui::label(QStringLiteral("Espaço"), "muted");
  takeKey->setAlignment(Qt::AlignCenter);
  middle->addWidget(takeKey);
  middle->addSpacing(10);
  outButton_ = button(QStringLiteral("Tirar do ar"), "outButton", QStringLiteral("Tira do ar, com a animação de saída, o último item que entrou"));
  connect(outButton_, &QPushButton::clicked, this, [this] { out(); });
  middle->addWidget(outButton_);
  auto* outKey = ui::label(QStringLiteral("Shift+Espaço"), "muted");
  outKey->setAlignment(Qt::AlignCenter);
  middle->addWidget(outKey);
  middle->addStretch();
  row->addLayout(middle);

  row->addWidget(monitorColumn(QStringLiteral("PROGRAMA"), QStringLiteral("program"), programView_), 1);
  root->addLayout(row);
}

void OperatePage::buildBottom(QVBoxLayout* root) {
  auto* row = new QHBoxLayout;
  row->setSpacing(14);

  // Alinhamento
  auto* listPanel = ui::panel();
  auto* listLayout = new QVBoxLayout(listPanel);
  listLayout->setContentsMargins(12, 12, 12, 12);
  listLayout->setSpacing(8);
  auto* listHeader = new QHBoxLayout;
  listHeader->addWidget(ui::label(QStringLiteral("ALINHAMENTO"), "section"));
  search_ = new QLineEdit;
  search_->setObjectName(QStringLiteral("search"));
  search_->setPlaceholderText(QStringLiteral("Pesquisar (Ctrl+F)"));
  search_->setClearButtonEnabled(true);
  listHeader->addWidget(search_, 1);
  addButton_ = button(QStringLiteral("Adicionar item"), "addButton", QStringLiteral("Um item novo a partir de uma cena (Ctrl+N)"));
  connect(addButton_, &QPushButton::clicked, this, [this] { showAddMenu(); });
  listHeader->addWidget(addButton_);
  listLayout->addLayout(listHeader);

  filter_.setSourceModel(&model_);
  list_ = new RundownView;
  list_->setObjectName(QStringLiteral("rundownList"));
  list_->setModel(&filter_);
  list_->setItemDelegate(new RundownDelegate(list_));
  list_->setSelectionMode(QAbstractItemView::SingleSelection);
  list_->setMouseTracking(true);
  list_->setUniformItemSizes(true);
  list_->setDragEnabled(true);
  list_->setAcceptDrops(true);
  list_->setDropIndicatorShown(true);
  list_->setDragDropMode(QAbstractItemView::InternalMove);
  list_->setDefaultDropAction(Qt::MoveAction);
  listLayout->addWidget(list_, 1);
  listHint_ = ui::label(QString(), "muted");
  listHint_->setObjectName(QStringLiteral("listHint"));
  listHint_->setWordWrap(true);
  listHint_->setTextInteractionFlags(Qt::TextSelectableByMouse);
  listLayout->addWidget(listHint_);
  row->addWidget(listPanel, 5);

  connect(search_, &QLineEdit::textChanged, this, [this](const QString& text) {
    list_->setDragEnabled(text.trimmed().isEmpty());  // com a pesquisa ligada as linhas não são todas: não se arrasta
    filter_.setQuery(text);
    syncSelection();
    refreshButtons();
  });
  connect(search_, &QLineEdit::returnPressed, this, [this] {
    // Enter escolhe o primeiro resultado e devolve o teclado ao alinhamento.
    if (filter_.rowCount() > 0) list_->setCurrentIndex(filter_.index(0, 0));
    list_->setFocus();
  });
  connect(list_->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex& current) {
    if (syncing_ || !current.isValid()) return;
    const QString id = current.data(RundownModel::IdRole).toString();
    if (id == cursorId() && client_->pendingCommands() == 0) return;
    flushEdits();
    send({{"command", "cursor"}, {"item", id}});
  });
  connect(list_, &QAbstractItemView::activated, this, [this] { focusFirstField(); });  // Enter ou duplo clique
  connect(&model_, &RundownModel::moveRequested, this, [this](const QString& id, int to) { send({{"command", "move"}, {"item", id}, {"to", to}}); });

  // Item
  auto* itemPanel = ui::panel();
  itemPanel->setFixedWidth(310);
  auto* itemLayout = new QVBoxLayout(itemPanel);
  itemLayout->setContentsMargins(14, 12, 14, 12);
  itemLayout->setSpacing(8);
  itemLayout->addWidget(ui::label(QStringLiteral("ITEM"), "section"));
  itemTitle_ = ui::label(QString(), "value");
  itemTitle_->setObjectName(QStringLiteral("itemTitle"));
  itemTitle_->setWordWrap(true);
  itemLayout->addWidget(itemTitle_);
  itemHint_ = ui::label(QString(), "muted");
  itemHint_->setObjectName(QStringLiteral("itemHint"));
  itemHint_->setWordWrap(true);
  itemLayout->addWidget(itemHint_);

  itemBody_ = new QWidget;
  itemBody_->setObjectName(QStringLiteral("itemBody"));
  auto* bodyLayout = new QVBoxLayout(itemBody_);
  bodyLayout->setContentsMargins(0, 0, 0, 0);
  bodyLayout->setSpacing(6);
  fieldsLayout_ = new QVBoxLayout;
  fieldsLayout_->setSpacing(4);
  bodyLayout->addLayout(fieldsLayout_);
  bodyLayout->addWidget(ui::label(QStringLiteral("NO ALINHAMENTO"), "section"));

  const auto labelled = [&](const QString& text, QWidget* widget, const QString& tip) {
    auto* line = new QHBoxLayout;
    auto* caption = ui::label(text, "muted");
    caption->setBuddy(widget);
    caption->setFixedWidth(92);
    widget->setToolTip(tip);
    line->addWidget(caption);
    line->addWidget(widget, 1);
    bodyLayout->addLayout(line);
  };
  nameEdit_ = new QLineEdit;
  nameEdit_->setObjectName(QStringLiteral("itemName"));
  nameEdit_->setPlaceholderText(QStringLiteral("o primeiro campo"));
  labelled(QStringLiteral("Nome do item"), nameEdit_, QStringLiteral("Como o item aparece no alinhamento. Vazio: mostra o primeiro campo preenchido"));
  layerSpin_ = new QSpinBox;
  layerSpin_->setObjectName(QStringLiteral("itemLayer"));
  layerSpin_->setRange(1, 20);
  layerSpin_->setButtonSymbols(QAbstractSpinBox::NoButtons);
  labelled(QStringLiteral("Camada"), layerSpin_, QStringLiteral("1 fica atrás, 20 fica à frente"));
  keyCombo_ = new QComboBox;
  keyCombo_->setObjectName(QStringLiteral("itemKey"));
  keyCombo_->addItem(QStringLiteral("nenhuma"), QString());
  for (int n = 1; n <= 12; n++) keyCombo_->addItem(QStringLiteral("F%1").arg(n), QStringLiteral("F%1").arg(n));
  labelled(QStringLiteral("Tecla"), keyCombo_, QStringLiteral("A tecla que põe este item no ar e, à segunda, o tira. Cada tecla serve um só item"));
  durationSpin_ = new QDoubleSpinBox;
  durationSpin_->setObjectName(QStringLiteral("itemDuration"));
  durationSpin_->setRange(0, 86400);
  durationSpin_->setDecimals(1);
  durationSpin_->setSingleStep(0.5);
  durationSpin_->setButtonSymbols(QAbstractSpinBox::NoButtons);
  durationSpin_->setSuffix(QStringLiteral(" s"));
  durationSpin_->setSpecialValueText(QStringLiteral("até ser tirado"));
  labelled(QStringLiteral("Tempo no ar"), durationSpin_, QStringLiteral("Ao fim deste tempo o item sai sozinho. 0: fica até ser tirado"));
  itemLayout->addWidget(itemBody_);
  itemLayout->addStretch();
  updateButton_ = button(QStringLiteral("Atualizar no ar · Ctrl+Enter"), "updateButton", QStringLiteral("Troca no ar o texto deste item, sem repetir a animação"));
  connect(updateButton_, &QPushButton::clicked, this, [this] { updateOnAir(); });
  itemLayout->addWidget(updateButton_);
  row->addWidget(itemPanel);

  // O que não é texto dos campos segue logo; depois o teclado volta ao alinhamento.
  connect(nameEdit_, &QLineEdit::editingFinished, this, [this] {
    if (shownItem_.isEmpty() || nameEdit_->text() == cursorItem().value(QStringLiteral("name")).toString()) return;
    send({{"command", "edit"}, {"item", shownItem_}, {"name", nameEdit_->text()}});
  });
  connect(nameEdit_, &QLineEdit::returnPressed, this, [this] { list_->setFocus(); });
  connect(layerSpin_, &QSpinBox::editingFinished, this, [this] {
    if (shownItem_.isEmpty() || layerSpin_->value() == cursorItem().value(QStringLiteral("layer")).toInt()) return;
    send({{"command", "edit"}, {"item", shownItem_}, {"layer", layerSpin_->value()}});
  });
  connect(keyCombo_, &QComboBox::activated, this, [this] {
    if (!shownItem_.isEmpty()) send({{"command", "edit"}, {"item", shownItem_}, {"key", keyCombo_->currentData().toString()}});
    list_->setFocus();
  });
  connect(durationSpin_, &QDoubleSpinBox::editingFinished, this, [this] {
    if (shownItem_.isEmpty() || qFuzzyCompare(durationSpin_->value() + 1.0, cursorItem().value(QStringLiteral("duration")).toDouble() + 1.0)) return;
    send({{"command", "edit"}, {"item", shownItem_}, {"duration", durationSpin_->value()}});
  });

  // No ar agora
  auto* airPanel = ui::panel();
  airPanel->setFixedWidth(300);
  auto* airLayout = new QVBoxLayout(airPanel);
  airLayout->setContentsMargins(12, 12, 12, 12);
  airLayout->setSpacing(8);
  airLayout->addWidget(ui::label(QStringLiteral("NO AR AGORA"), "section"));
  auto* host = new QWidget;
  host->setObjectName(QStringLiteral("onAirPanel"));
  onAirLayout_ = new QVBoxLayout(host);
  onAirLayout_->setContentsMargins(0, 0, 0, 0);
  onAirLayout_->setSpacing(6);
  auto* scroll = new QScrollArea;
  scroll->setWidgetResizable(true);
  scroll->setWidget(host);
  scroll->setFocusPolicy(Qt::NoFocus);
  airLayout->addWidget(scroll, 1);
  freeLayers_ = ui::label(QString(), "muted");
  freeLayers_->setObjectName(QStringLiteral("freeLayers"));
  airLayout->addWidget(freeLayers_);
  row->addWidget(airPanel);

  root->addLayout(row, 1);
}

// ------------------------------------------------------------------------------------------- o que chega

QJsonObject OperatePage::scene(const QString& id) const {
  for (const auto& entry : scenes_)
    if (entry.toObject().value(QStringLiteral("id")).toString() == id) return entry.toObject();
  return {};
}

void OperatePage::showScenes(const QJsonArray& scenes) {
  scenes_ = scenes;
  refreshItemPanel();  // só refaz os campos se os títulos ou a ordem mudaram: não tira o cursor a quem escreve
  onAirSignature_.clear();
  refreshOnAir();
  refreshButtons();
}

void OperatePage::showRundown(const QJsonObject& rundown) {
  rundown_ = rundown;
  sinceRundown_.restart();
  model_.setRundown(rundown);
  syncSelection();

  const QString project = rundown.value(QStringLiteral("project")).toObject().value(QStringLiteral("name")).toString();
  const QString name = rundown.value(QStringLiteral("rundown")).toObject().value(QStringLiteral("name")).toString();
  projectButton_->setText(project.isEmpty() ? QStringLiteral("Projeto › Alinhamento") : QStringLiteral("%1 › %2").arg(project, name));

  refreshItemPanel();
  refreshOnAir();
  refreshButtons();
  refreshPreviewMessage();

  if (!focusWhenShown_.isEmpty() && focusWhenShown_ == cursorId() && shownItem_ == focusWhenShown_) {
    focusWhenShown_.clear();
    focusFirstField();
  }
}

void OperatePage::showState(const QJsonObject& state) {
  QStringList parts;
  const QJsonObject resolution = state.value(QStringLiteral("resolution")).toObject();
  if (!resolution.isEmpty()) parts.append(QStringLiteral("%1 × %2").arg(resolution.value(QStringLiteral("width")).toInt()).arg(resolution.value(QStringLiteral("height")).toInt()));
  const QJsonArray outputs = state.value(QStringLiteral("outputs")).toArray();
  bool lost = false;
  for (const auto& entry : outputs) lost = lost || entry.toObject().value(QStringLiteral("status")).toString() != QLatin1String("ok");
  if (outputs.size() == 1) parts.append(QStringLiteral("Saída: %1").arg(outputs[0].toObject().value(QStringLiteral("name")).toString()));
  else if (outputs.size() > 1) parts.append(QStringLiteral("%1 saídas").arg(outputs.size()));
  if (lost) parts.append(QStringLiteral("HÁ UMA SAÍDA PERDIDA"));
  if (!state.value(QStringLiteral("outputProblems")).toArray().isEmpty()) parts.append(QStringLiteral("há saídas que não abriram"));
  infoLabel_->setText(parts.join(QStringLiteral(" · ")));
  infoLabel_->setProperty("role", lost ? "alert" : "muted");
  ui::restyle(infoLabel_);
  refreshOnAir();
}

// A seleção da lista é o item da antevisão. Acerta-se pelo motor só quando não há pedidos a caminho: senão,
// a resposta a um pedido antigo puxava a seleção para trás enquanto o operador anda pela lista.
void OperatePage::syncSelection() {
  if (client_->pendingCommands() > 0) return;
  const int row = model_.rowOf(cursorId());
  const QModelIndex wanted = row < 0 ? QModelIndex() : filter_.mapFromSource(model_.index(row));
  if (list_->currentIndex() == wanted) return;
  syncing_ = true;
  if (wanted.isValid()) {
    list_->setCurrentIndex(wanted);
    list_->scrollTo(wanted);
  } else {
    list_->selectionModel()->clearCurrentIndex();
    list_->clearSelection();
  }
  syncing_ = false;
}

// -------------------------------------------------------------------------------------------- painel Item

void OperatePage::refreshItemPanel() {
  const QJsonObject item = cursorItem();
  const QString id = item.value(QStringLiteral("id")).toString();
  QString fieldsNow;
  for (const auto& [field, title] : fieldRows(item)) fieldsNow += field + QLatin1Char('\x1f') + title + QLatin1Char('\x1e');
  if (id != shownItem_ || fieldsNow != shownFields_) {
    flushEdits();
    shownItem_ = id;
    shownFields_ = fieldsNow;
    rebuildItemPanel();
  }
  itemBody_->setVisible(!id.isEmpty());
  if (id.isEmpty()) {
    itemTitle_->setText(QString());
    itemHint_->setText(model_.rowCount() == 0 ? QStringLiteral("Os campos do item escolhido aparecem aqui.")
                                              : QStringLiteral("Fim do alinhamento. Escolha um item com as setas ou com o rato."));
    itemHint_->show();
    return;
  }
  itemTitle_->setText(QStringLiteral("%1 · %2").arg(item.value(QStringLiteral("title")).toString(), item.value(QStringLiteral("sceneName")).toString()));
  const QString problem = item.value(QStringLiteral("problem")).toString();
  itemHint_->setVisible(!problem.isEmpty());
  if (!problem.isEmpty()) itemHint_->setText(QStringLiteral("Este item não pode ir para o ar: %1").arg(problem));

  // O que o motor diz entra em tudo menos no campo em que se está a escrever.
  const QJsonObject fields = item.value(QStringLiteral("fields")).toObject();
  for (auto it = fieldEdits_.begin(); it != fieldEdits_.end(); ++it) {
    if (it.value()->hasFocus() || dirtyFields_.contains(it.key())) continue;
    const QString value = fields.value(it.key()).toString();
    if (it.value()->text() != value) it.value()->setText(value);
  }
  if (!nameEdit_->hasFocus()) nameEdit_->setText(item.value(QStringLiteral("name")).toString());
  if (!layerSpin_->hasFocus()) layerSpin_->setValue(item.value(QStringLiteral("layer")).toInt(10));
  if (!keyCombo_->hasFocus()) keyCombo_->setCurrentIndex(qMax(0, keyCombo_->findData(item.value(QStringLiteral("key")).toString())));
  if (!durationSpin_->hasFocus()) durationSpin_->setValue(item.value(QStringLiteral("duration")).toDouble());
}

QList<QPair<QString, QString>> OperatePage::fieldRows(const QJsonObject& item) const {
  // Os campos pela ordem da cena, com os títulos dela; depois os que o item tenha e a cena já não.
  QList<QPair<QString, QString>> rows;
  if (item.isEmpty()) return rows;
  for (const auto& entry : scene(item.value(QStringLiteral("scene")).toString()).value(QStringLiteral("fields")).toArray())
    rows.append({entry.toObject().value(QStringLiteral("id")).toString(), entry.toObject().value(QStringLiteral("title")).toString()});
  const QJsonObject fields = item.value(QStringLiteral("fields")).toObject();
  for (auto it = fields.begin(); it != fields.end(); ++it) {
    bool known = false;
    for (const auto& row : std::as_const(rows)) known = known || row.first == it.key();
    if (!known) rows.append({it.key(), it.key()});
  }
  return rows;
}

void OperatePage::rebuildItemPanel() {
  ui::clearLayout(fieldsLayout_);
  fieldEdits_.clear();
  fieldOrder_.clear();
  dirtyFields_.clear();
  const QJsonObject item = cursorItem();
  if (item.isEmpty()) return;

  const QJsonObject fields = item.value(QStringLiteral("fields")).toObject();
  for (const auto& [id, title] : fieldRows(item)) {
    auto* edit = new QLineEdit(fields.value(id).toString());
    edit->setObjectName(QStringLiteral("field_") + id);
    auto* caption = ui::label(title, "muted");
    caption->setBuddy(edit);
    fieldsLayout_->addWidget(caption);
    fieldsLayout_->addWidget(edit);
    fieldEdits_.insert(id, edit);
    fieldOrder_.append(id);
    connect(edit, &QLineEdit::textEdited, this, [this, id] {
      dirtyFields_.insert(id);
      editTimer_.start(200);  // a antevisão acompanha o que se escreve, sem um pedido por tecla
    });
    connect(edit, &QLineEdit::editingFinished, this, [this] { flushEdits(); });
    connect(edit, &QLineEdit::returnPressed, this, [this, id] {
      // Enter passa ao campo seguinte; no último devolve o teclado ao alinhamento.
      const qsizetype next = fieldOrder_.indexOf(id) + 1;
      if (next < fieldOrder_.size()) {
        fieldEdits_.value(fieldOrder_[next])->setFocus();
        fieldEdits_.value(fieldOrder_[next])->selectAll();
      } else {
        list_->setFocus();
      }
    });
  }
  fieldsLayout_->addSpacing(6);
}

void OperatePage::flushEdits() {
  editTimer_.stop();
  if (dirtyFields_.isEmpty() || shownItem_.isEmpty()) {
    dirtyFields_.clear();
    return;
  }
  QJsonObject fields;
  for (const QString& id : std::as_const(dirtyFields_))
    if (QLineEdit* edit = fieldEdits_.value(id)) fields.insert(id, edit->text());
  dirtyFields_.clear();
  send({{"command", "edit"}, {"item", shownItem_}, {"fields", fields}});
}

void OperatePage::focusFirstField() {
  if (fieldOrder_.isEmpty()) return;
  QLineEdit* first = fieldEdits_.value(fieldOrder_.first());
  first->setFocus();
  first->selectAll();
}

// ------------------------------------------------------------------------------------------ No ar agora

void OperatePage::refreshOnAir() {
  const QJsonArray layers = client_->state().value(QStringLiteral("layers")).toArray();
  const QJsonArray air = rundown_.value(QStringLiteral("onAir")).toArray();
  // Que item está em cada camada, e quanto tempo lhe falta.
  QMap<int, QString> itemOf;
  remainingAtReceipt_.clear();
  for (const auto& entry : air) {
    const QJsonObject o = entry.toObject();
    itemOf.insert(o.value(QStringLiteral("layer")).toInt(), o.value(QStringLiteral("item")).toString());
    if (!o.value(QStringLiteral("remainingMs")).isNull()) remainingAtReceipt_.insert(o.value(QStringLiteral("layer")).toInt(), o.value(QStringLiteral("remainingMs")).toInteger());
  }

  // Só se refaz quando alguma coisa do que se mostra mudou: os botões ficam onde estão.
  QString signature;
  for (const auto& entry : layers) {
    const QJsonObject layer = entry.toObject();
    const int number = layer.value(QStringLiteral("layer")).toInt();
    const QJsonObject item = model_.item(itemOf.value(number));
    signature += QStringLiteral("%1|%2|%3|%4|%5|%6|%7;")
                     .arg(number)
                     .arg(layer.value(QStringLiteral("scene")).toString(), layer.value(QStringLiteral("state")).toString(), itemOf.value(number),
                          item.value(QStringLiteral("title")).toString(), firstText(layer.value(QStringLiteral("fields")).toObject()))
                     .arg(remainingAtReceipt_.contains(number) ? 1 : 0);
  }
  signature += QString::number(scenes_.size());
  const int maxLayers = client_->state().value(QStringLiteral("maxLayers")).toInt(20);
  freeLayers_->setText(client_->connected() ? QStringLiteral("%1 camadas livres").arg(maxLayers - static_cast<int>(layers.size())) : QString());
  if (signature == onAirSignature_ && onAirLayout_->count() > 0) {
    refreshCountdowns();
    return;
  }
  onAirSignature_ = signature;
  ui::clearLayout(onAirLayout_);
  countdowns_.clear();

  if (layers.isEmpty()) {
    onAirLayout_->addWidget(ui::label(QStringLiteral("Nada no ar."), "muted"));
    onAirLayout_->addStretch();
    return;
  }
  // A camada da frente primeiro.
  for (qsizetype i = layers.size() - 1; i >= 0; i--) {
    const QJsonObject layer = layers[i].toObject();
    const int number = layer.value(QStringLiteral("layer")).toInt();
    const bool leaving = layer.value(QStringLiteral("state")).toString() == QLatin1String("out");
    const QString itemId = itemOf.value(number);
    const QJsonObject item = model_.item(itemId);
    const QString sceneId = layer.value(QStringLiteral("scene")).toString();
    const QString sceneName = scene(sceneId).value(QStringLiteral("name")).toString(sceneId);
    const QString title = !item.isEmpty() ? item.value(QStringLiteral("title")).toString() : firstText(layer.value(QStringLiteral("fields")).toObject());

    auto* rowFrame = new QFrame;
    rowFrame->setProperty("row", true);
    rowFrame->setObjectName(QStringLiteral("onAir_%1").arg(number));
    // Em cima: a etiqueta, a camada e o botão. Por baixo, em toda a largura: o que é, e quanto falta para sair.
    auto* rowLayout = new QVBoxLayout(rowFrame);
    rowLayout->setContentsMargins(10, 8, 8, 8);
    rowLayout->setSpacing(4);
    auto* top = new QHBoxLayout;
    auto* tag = new QLabel(leaving ? QStringLiteral("A SAIR") : QStringLiteral("NO AR"));
    tag->setProperty("tag", leaving ? "leaving" : "onair");
    top->addWidget(tag);
    auto* layerLabel = ui::label(QStringLiteral("C%1").arg(number), "muted");
    layerLabel->setToolTip(QStringLiteral("Camada %1").arg(number));
    top->addWidget(layerLabel);
    top->addStretch();
    auto* head = new QLabel(title.isEmpty() ? sceneName : title);
    head->setMinimumWidth(40);
    head->setToolTip(head->text());
    auto* countdown = ui::label(title.isEmpty() ? QString() : sceneName, "muted");
    countdown->setMinimumWidth(40);
    if (remainingAtReceipt_.contains(number)) {
      countdown->setObjectName(QStringLiteral("countdown_%1").arg(number));
      countdown->setProperty("scene", title.isEmpty() ? QString() : sceneName);
      countdowns_.insert(number, countdown);
    }
    auto* outLayer = button(QStringLiteral("Tirar"), qPrintable(QStringLiteral("outLayer_%1").arg(number)), QStringLiteral("Tira esta camada do ar, com a animação de saída"));
    outLayer->setEnabled(!leaving);
    connect(outLayer, &QPushButton::clicked, this, [this, number, itemId] {
      if (!itemId.isEmpty() && model_.rowOf(itemId) >= 0) send({{"command", "out"}, {"item", itemId}});
      else client_->stop(number);  // posto no ar pela API, sem item do alinhamento
    });
    top->addWidget(outLayer);
    rowLayout->addLayout(top);
    rowLayout->addWidget(head);
    rowLayout->addWidget(countdown);
    countdown->setVisible(!countdown->text().isEmpty() || remainingAtReceipt_.contains(number));
    onAirLayout_->addWidget(rowFrame);
  }
  onAirLayout_->addStretch();
  refreshCountdowns();
}

void OperatePage::refreshCountdowns() {
  for (auto it = countdowns_.begin(); it != countdowns_.end(); ++it) {
    const qint64 left = qMax<qint64>(0, remainingAtReceipt_.value(it.key()) - sinceRundown_.elapsed());
    const QString sceneName = it.value()->property("scene").toString();
    const QString leaves = QStringLiteral("sai em %1 s").arg((left + 999) / 1000);
    it.value()->setText(sceneName.isEmpty() ? leaves : QStringLiteral("%1 · %2").arg(sceneName, leaves));
  }
}

// --------------------------------------------------------------------------------------------- monitores

void OperatePage::refreshMonitors() {
  if (!client_->connected()) {
    programView_->setMessage(QStringLiteral("À espera do motor"));
    return;
  }
  const QString name = client_->state().value(QStringLiteral("monitors")).toObject().value(QStringLiteral("name")).toString();
  if (name != source_.name()) source_.open(name);
  if (!source_.isOpen()) {
    programView_->setMessage(client_->state().isEmpty() ? QStringLiteral("À espera do motor") : QStringLiteral("Sem imagem do motor"));
    return;
  }
  programView_->setMessage(QString());
  if (!isVisible()) return;
  QImage image;
  if (source_.read(0, image)) programView_->setImage(image);
  if (source_.read(1, image)) previewView_->setImage(image);
}

void OperatePage::refreshPreviewMessage() {
  if (!client_->connected()) {
    previewView_->setMessage(QStringLiteral("À espera do motor"));
    return;
  }
  const QString error = rundown_.value(QStringLiteral("previewError")).toString();
  if (!error.isEmpty()) previewView_->setMessage(QStringLiteral("Não se consegue mostrar este item: %1").arg(error));
  else if (cursorId().isEmpty()) previewView_->setMessage(model_.rowCount() == 0 ? QStringLiteral("Alinhamento vazio") : QStringLiteral("Fim do alinhamento"));
  else previewView_->setMessage(QString());
}

void OperatePage::refreshButtons() {
  const bool connected = client_->connected();
  const QJsonObject item = cursorItem();
  takeButton_->setEnabled(connected && !item.isEmpty() && item.value(QStringLiteral("problem")).toString().isEmpty());
  // "Tirar do ar" só serve enquanto o último item que entrou ainda lá estiver.
  const QString last = rundown_.value(QStringLiteral("lastTaken")).toString();
  bool lastOnAir = false;
  for (const auto& entry : rundown_.value(QStringLiteral("onAir")).toArray()) lastOnAir = lastOnAir || (!last.isEmpty() && entry.toObject().value(QStringLiteral("item")).toString() == last);
  outButton_->setEnabled(connected && lastOnAir);
  clearButton_->setEnabled(connected);
  addButton_->setEnabled(connected);
  search_->setEnabled(connected);
  list_->setEnabled(connected);
  itemBody_->setEnabled(connected);
  projectButton_->setEnabled(connected);
  const bool dirty = item.value(QStringLiteral("dirty")).toBool() || (!dirtyFields_.isEmpty() && item.value(QStringLiteral("status")).toString() == QLatin1String("onair"));
  updateButton_->setEnabled(connected && dirty);
  updateButton_->setVisible(!item.isEmpty());

  // O que dizer por baixo da lista quando ela não tem linhas.
  QString hint;
  if (!connected) hint = QStringLiteral("À espera do motor.");
  else if (scenes_.isEmpty() && model_.rowCount() == 0)
    hint = QStringLiteral("Ainda não há cenas. Cada cena é uma pasta com um ficheiro scene.json dentro de:\n%1").arg(QDir::toNativeSeparators(QDir(workspace_).filePath(QStringLiteral("cenas"))));
  else if (model_.rowCount() == 0) hint = QStringLiteral("Este alinhamento está vazio. Use \"Adicionar item\" para criar o primeiro.");
  else if (filter_.rowCount() == 0) hint = QStringLiteral("Nenhum item corresponde à pesquisa.");
  listHint_->setText(hint);
  listHint_->setVisible(!hint.isEmpty());
}

// ------------------------------------------------------------------------------------------------ ações

void OperatePage::send(const QJsonObject& body, EngineClient::Reply onDone) { client_->rundownCommand(body, std::move(onDone)); }

bool OperatePage::inTextField() const {
  QWidget* focus = QApplication::focusWidget();
  return focus && isAncestorOf(focus) && (qobject_cast<QLineEdit*>(focus) || qobject_cast<QAbstractSpinBox*>(focus) || qobject_cast<QComboBox*>(focus));
}

// Com o cursor num campo, numa caixa de escolha ou num número, o teclado é de quem está a editar o item: as
// teclas que põem no ar, tiram ou removem não fazem nada. (Num campo de texto nem chegam cá: o campo fica com elas.)
void OperatePage::take() {
  if (!takeButton_->isEnabled() || inTextField()) return;
  flushEdits();
  send({{"command", "take"}});
  search_->clear();  // para se ver onde ficou a antevisão
}

void OperatePage::out() {
  if (!outButton_->isEnabled() || inTextField()) return;
  send({{"command", "out"}});
}

// Esc limpa tudo, menos quando se está a escrever: aí só sai do campo. Quem carrega em Esc para desistir de
// uma edição não pode tirar tudo do ar.
void OperatePage::escape() {
  if (inTextField()) {
    if (QApplication::focusWidget() == search_) search_->clear();
    flushEdits();
    list_->setFocus();
    return;
  }
  if (clearButton_->isEnabled()) client_->clearAll();
}

void OperatePage::toggleKey(int number) {
  if (!client_->connected()) return;
  const QString wanted = QStringLiteral("F%1").arg(number);
  for (int row = 0; row < model_.rowCount(); row++) {
    const QJsonObject item = model_.itemAt(row);
    if (item.value(QStringLiteral("key")).toString() != wanted) continue;
    flushEdits();
    send({{"command", "toggle"}, {"item", item.value(QStringLiteral("id")).toString()}});
    return;
  }
}

void OperatePage::removeCurrent() {
  if (cursorId().isEmpty() || !client_->connected() || inTextField()) return;
  dirtyFields_.clear();  // o que se estava a escrever era deste item
  send({{"command", "remove"}, {"item", cursorId()}});
}

void OperatePage::restoreRemoved() {
  if (rundown_.value(QStringLiteral("canUndo")).toBool()) send({{"command", "restore-removed"}});
}

void OperatePage::duplicateCurrent() {
  if (cursorId().isEmpty() || !client_->connected()) return;
  flushEdits();
  send({{"command", "duplicate"}, {"item", cursorId()}}, [this](const QJsonObject& reply) { focusWhenShown_ = reply.value(QStringLiteral("item")).toString(); });
}

void OperatePage::moveCurrent(int delta) {
  const int row = model_.rowOf(cursorId());
  if (row < 0 || !search_->text().trimmed().isEmpty()) return;
  const int target = row + delta;
  if (target < 0 || target >= model_.rowCount()) return;
  send({{"command", "move"}, {"item", cursorId()}, {"to", target}});
}

void OperatePage::updateOnAir() {
  if (cursorId().isEmpty() || !client_->connected()) return;
  const bool pending = !dirtyFields_.isEmpty();
  flushEdits();
  if (!pending && !cursorItem().value(QStringLiteral("dirty")).toBool()) return;
  if (cursorItem().value(QStringLiteral("status")).toString().isEmpty()) return;  // não está no ar
  send({{"command", "update"}, {"item", cursorId()}});
}

void OperatePage::showAddMenu() {
  if (!addButton_->isEnabled()) return;
  client_->requestScenes();  // a lista fica atualizada para a próxima vez
  QMenu menu(this);
  if (scenes_.isEmpty()) {
    menu.addAction(QStringLiteral("Ainda não há cenas na pasta de trabalho"))->setEnabled(false);
  } else {
    for (const auto& entry : std::as_const(scenes_)) {
      const QJsonObject s = entry.toObject();
      const QString id = s.value(QStringLiteral("id")).toString();
      const QString error = s.value(QStringLiteral("error")).toString();
      QAction* action = menu.addAction(error.isEmpty() ? s.value(QStringLiteral("name")).toString() : QStringLiteral("%1  (com erros)").arg(s.value(QStringLiteral("name")).toString()));
      if (!error.isEmpty()) action->setToolTip(error);
      connect(action, &QAction::triggered, this, [this, id] { addItem(id); });
    }
  }
  menu.exec(addButton_->mapToGlobal(QPoint(0, addButton_->height())));
}

void OperatePage::addItem(const QString& sceneId) {
  flushEdits();
  QJsonObject body{{"command", "add"}, {"scene", sceneId}};
  if (!cursorId().isEmpty()) body.insert(QStringLiteral("after"), cursorId());
  send(body, [this](const QJsonObject& reply) { focusWhenShown_ = reply.value(QStringLiteral("item")).toString(); });
}
