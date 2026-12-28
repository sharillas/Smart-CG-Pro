#include "editor_page.h"

#include <QApplication>
#include <QCheckBox>
#include <QColorDialog>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QPointer>
#include <QRegularExpression>
#include <QScrollArea>
#include <QShortcut>
#include <QTimer>

#include <smartcg/core/media_import.h>
#include <smartcg/core/scene_json.h>
#include <smartcg/core/video_source.h>

#include <filesystem>
#include <memory>
#include <vector>

#include "animation_presets.h"
#include "preset_dialog.h"
#include "widgets.h"

namespace {

QPushButton* smallButton(const QString& text, const QString& name, const QString& tip = QString()) {
  auto* button = new QPushButton(text);
  button->setObjectName(name);
  button->setProperty("toggle", true);  // o estilo dos botões pequenos
  if (!tip.isEmpty()) button->setToolTip(tip);
  return button;
}

QDoubleSpinBox* numberBox(const QString& name, double min, double max, int decimals = 0, const QString& suffix = QString()) {
  auto* box = new QDoubleSpinBox;
  box->setObjectName(name);
  box->setRange(min, max);
  box->setDecimals(decimals);
  box->setKeyboardTracking(false);  // só conta quando se acaba de escrever: um número a meio não é uma alteração
  if (!suffix.isEmpty()) box->setSuffix(suffix);
  return box;
}

QScrollArea* scrolled(QWidget* content) {
  auto* area = new QScrollArea;
  area->setWidgetResizable(true);
  area->setFrameShape(QFrame::NoFrame);
  area->setWidget(content);
  return area;
}

void setText(QLineEdit* edit, const QString& text) {
  if (edit->text() != text) edit->setText(text);
}

void setNumber(QDoubleSpinBox* box, double value) {
  if (qAbs(box->value() - value) > 1e-9) box->setValue(value);
}

void setNumber(QSpinBox* box, int value) {
  if (box->value() != value) box->setValue(value);
}

void selectData(QComboBox* combo, const QVariant& data) {
  const int index = combo->findData(data);
  if (index >= 0 && index != combo->currentIndex()) combo->setCurrentIndex(index);
}

}  // namespace

EditorPage::EditorPage(EngineClient* client, const QString& workspace, QWidget* parent) : QWidget(parent), client_(client), workspace_(workspace) {
  chooseNewScene = [this](const QJsonArray& presets) {
    PresetDialog dialog(presets, this);
    if (dialog.exec() != QDialog::Accepted) return NewScene{};
    return NewScene{dialog.presetId(), dialog.sceneName()};
  };
  confirm = [this](const QString& question) {
    QMessageBox box(QMessageBox::Question, QStringLiteral("Apagar"), question, QMessageBox::NoButton, this);
    QPushButton* yes = box.addButton(QStringLiteral("Apagar"), QMessageBox::DestructiveRole);
    box.setDefaultButton(box.addButton(QStringLiteral("Manter"), QMessageBox::RejectRole));
    box.exec();
    return box.clickedButton() == yes;
  };
  askUnsaved = [this](const QString& name) {
    QMessageBox box(QMessageBox::Question, QStringLiteral("Alterações por gravar"), QStringLiteral("A cena «%1» tem alterações por gravar.").arg(name), QMessageBox::NoButton, this);
    QPushButton* saveIt = box.addButton(QStringLiteral("Gravar"), QMessageBox::AcceptRole);
    QPushButton* discard = box.addButton(QStringLiteral("Não gravar"), QMessageBox::DestructiveRole);
    box.addButton(QStringLiteral("Continuar a editar"), QMessageBox::RejectRole);
    box.setDefaultButton(saveIt);
    box.exec();
    return box.clickedButton() == saveIt ? Unsaved::Save : box.clickedButton() == discard ? Unsaved::Discard : Unsaved::Cancel;
  };
  askVideoFile = [this] {
    return QFileDialog::getOpenFileName(this, QStringLiteral("Escolher um vídeo ou o primeiro ficheiro de uma sequência"), QString(),
                                        QStringLiteral("Vídeos e sequências (*.mov *.mp4 *.m4v *.mkv *.avi *.mxf *.webm *.gif *.png *.tga *.tif *.tiff)"));
  };
  connect(&importTimer_, &QTimer::timeout, this, [this] { pollImport(); });
  askImageFile = [this] { return QFileDialog::getOpenFileName(this, QStringLiteral("Escolher uma imagem"), QString(), QStringLiteral("Imagens (*.png *.jpg *.jpeg *.bmp *.tif *.tiff *.svg)")); };

  auto* root = new QHBoxLayout(this);
  root->setContentsMargins(20, 16, 20, 16);
  root->setSpacing(14);
  buildScenes();
  root->addWidget(buildStage(), 1);
  root->addWidget(buildSide());

  connect(&document_, &SceneDocument::changed, this, [this] { documentChanged(); });
  connect(&document_, &SceneDocument::selectionChanged, this, [this] { selectionChanged(); });
  connect(&document_, &SceneDocument::dirtyChanged, this, [this](bool dirty) {
    refreshButtons();
    Q_EMIT unsavedChanged(dirty);
  });
  connect(&document_, &SceneDocument::historyChanged, this, [this] { refreshButtons(); });

  connect(client_, &EngineClient::scenesReceived, this, [this](const QJsonArray& scenes) { showScenes(scenes); });
  connect(client_, &EngineClient::connectedChanged, this, [this](bool connected) {
    refreshStageMessage();
    if (!connected) return;
    client_->requestScenes();
    sendStage();  // um motor relançado tem o palco vazio
  });

  connect(&monitorTimer_, &QTimer::timeout, this, [this] { refreshMonitor(); });
  connect(&playTimer_, &QTimer::timeout, this, [this] { tickPlayback(); });

  new QShortcut(QKeySequence(QKeySequence::Save), this, [this] { save(); }, Qt::WidgetWithChildrenShortcut);
  new QShortcut(QKeySequence(QKeySequence::Undo), this, [this] { document_.undo(); }, Qt::WidgetWithChildrenShortcut);
  new QShortcut(QKeySequence(QKeySequence::Redo), this, [this] { document_.redo(); }, Qt::WidgetWithChildrenShortcut);

  documentChanged();
  selectionChanged();
}

EditorPage::~EditorPage() {
  // Um campo a meio de ser escrito avisa quando é destruído: nessa altura já não há página para o ouvir.
  const QList<QWidget*> children = findChildren<QWidget*>();
  for (QWidget* child : children) child->disconnect(this);
  document_.disconnect(this);
}

EngineClient::Reply EditorPage::guarded(std::function<void(const QJsonObject&)> reply) {
  return [self = QPointer<EditorPage>(this), reply = std::move(reply)](const QJsonObject& body) {
    if (self) reply(body);
  };
}

// ---------------------------------------------------------------------------------------------- construção

void EditorPage::buildScenes() {
  // A lista de cenas não ocupa uma coluna: abre por baixo do botão "Cenas", escolhe-se e fecha.
  scenesPopup_ = ui::panel(this);
  scenesPopup_->setWindowFlag(Qt::Popup);
  scenesPopup_->setObjectName(QStringLiteral("scenesPopup"));
  scenesPopup_->setFixedWidth(300);
  auto* layout = new QVBoxLayout(scenesPopup_);
  layout->setContentsMargins(8, 8, 8, 8);
  sceneList_ = new QListWidget;
  sceneList_->setObjectName(QStringLiteral("sceneList"));
  sceneList_->setMinimumHeight(120);
  sceneList_->setMaximumHeight(360);
  layout->addWidget(sceneList_);
  scenesPopup_->hide();

  scenesButton_ = new QPushButton(QStringLiteral("Cenas  ▾"));
  scenesButton_->setObjectName(QStringLiteral("scenesButton"));
  scenesButton_->setToolTip(QStringLiteral("Escolher a cena a editar"));
  newButton_ = smallButton(QStringLiteral("Nova"), QStringLiteral("newSceneButton"), QStringLiteral("Criar uma cena nova, em branco ou a partir de um preset"));
  duplicateSceneButton_ = smallButton(QStringLiteral("Duplicar"), QStringLiteral("duplicateSceneButton"), QStringLiteral("Duplicar a cena aberta"));
  deleteSceneButton_ = smallButton(QStringLiteral("Apagar"), QStringLiteral("deleteSceneButton"), QStringLiteral("Apagar a cena aberta (vai para a pasta lixo)"));
  deleteSceneButton_->setProperty("danger", true);

  connect(scenesButton_, &QPushButton::clicked, this, [this] {
    scenesPopup_->move(scenesButton_->mapToGlobal(QPoint(0, scenesButton_->height() + 4)));
    scenesPopup_->show();
    sceneList_->setFocus();
  });
  const auto sceneChosen = [this](QListWidgetItem* item) {
    const QString id = item ? item->data(Qt::UserRole).toString() : QString();
    selectOpenScene();  // a lista mostra a cena que está aberta; só muda quando a outra chegar
    scenesPopup_->hide();
    if (!id.isEmpty() && id != document_.id()) openScene(id);
  };
  connect(sceneList_, &QListWidget::itemClicked, this, sceneChosen);
  connect(sceneList_, &QListWidget::itemActivated, this, sceneChosen);
  connect(newButton_, &QPushButton::clicked, this, [this] { newScene(); });
  connect(duplicateSceneButton_, &QPushButton::clicked, this, [this] { duplicateScene(); });
  connect(deleteSceneButton_, &QPushButton::clicked, this, [this] { deleteScene(); });
}

QWidget* EditorPage::buildStage() {
  auto* column = new QWidget;
  auto* layout = new QVBoxLayout(column);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(10);

  auto* top = new QHBoxLayout;
  top->setSpacing(8);
  top->addWidget(scenesButton_);
  title_ = ui::label(QStringLiteral("Editor"), "title");
  title_->setObjectName(QStringLiteral("editorTitle"));
  top->addWidget(title_, 1);
  top->addWidget(newButton_);
  top->addWidget(duplicateSceneButton_);
  top->addWidget(deleteSceneButton_);
  marginsButton_ = smallButton(QStringLiteral("Margens"), QStringLiteral("marginsButton"), QStringLiteral("Mostrar as margens de segurança"));
  marginsButton_->setCheckable(true);
  top->addWidget(marginsButton_);
  layout->addLayout(top);

  stage_ = new StageView;
  stage_->setObjectName(QStringLiteral("stage"));
  layout->addWidget(stage_, 1);

  auto* bottom = new QHBoxLayout;
  bottom->setSpacing(8);
  playInButton_ = new QPushButton(QStringLiteral("▶ Entrada"));
  playInButton_->setObjectName(QStringLiteral("playInButton"));
  playInButton_->setToolTip(QStringLiteral("Ver a animação de entrada"));
  playOutButton_ = new QPushButton(QStringLiteral("▶ Saída"));
  playOutButton_->setObjectName(QStringLiteral("playOutButton"));
  playOutButton_->setToolTip(QStringLiteral("Ver a animação de saída"));
  status_ = ui::label(QString(), "alert");
  status_->setObjectName(QStringLiteral("editorStatus"));
  status_->setWordWrap(true);
  undoButton_ = new QPushButton(QStringLiteral("Anular"));
  undoButton_->setObjectName(QStringLiteral("undoButton"));
  undoButton_->setToolTip(QStringLiteral("Ctrl+Z"));
  redoButton_ = new QPushButton(QStringLiteral("Refazer"));
  redoButton_->setObjectName(QStringLiteral("redoButton"));
  redoButton_->setToolTip(QStringLiteral("Ctrl+Y"));
  saveButton_ = ui::accentButton(QStringLiteral("Gravar"));
  saveButton_->setObjectName(QStringLiteral("saveButton"));
  saveButton_->setToolTip(QStringLiteral("Ctrl+S"));
  bottom->addWidget(playInButton_);
  bottom->addWidget(playOutButton_);
  bottom->addWidget(status_, 1);
  bottom->addWidget(undoButton_);
  bottom->addWidget(redoButton_);
  bottom->addWidget(saveButton_);
  layout->addLayout(bottom);

  connect(marginsButton_, &QPushButton::toggled, this, [this](bool on) { stage_->setMargins(on); });
  connect(playInButton_, &QPushButton::clicked, this, [this] { play(QStringLiteral("in")); });
  connect(playOutButton_, &QPushButton::clicked, this, [this] { play(QStringLiteral("out")); });
  connect(undoButton_, &QPushButton::clicked, this, [this] { document_.undo(); });
  connect(redoButton_, &QPushButton::clicked, this, [this] { document_.redo(); });
  connect(saveButton_, &QPushButton::clicked, this, [this] { save(); });

  connect(stage_, &StageView::nodeClicked, this, [this](const QString& id) { document_.select(id); });
  connect(stage_, &StageView::dragStarted, this, [this](const QString& id) {
    const QJsonObject node = document_.node(id);
    dragNode_ = QPointF(node.value(QStringLiteral("x")).toDouble(), node.value(QStringLiteral("y")).toDouble());
    for (const StageBox& box : boxes_)
      if (box.id == id) dragBox_ = box.rect.topLeft();
    dragging_ = true;
    document_.beginGroup();  // o arrasto inteiro é um passo de anular
  });
  connect(stage_, &StageView::moved, this, [this](const QString& id, const QPointF& topLeft) {
    // O nó anda o mesmo que a caixa andou: num texto centrado, o x do nó não é o canto da caixa.
    const QPointF at = dragNode_ + (topLeft - dragBox_);
    for (StageBox& box : boxes_)
      if (box.id == id) box.rect.moveTo(topLeft);
    stage_->setBoxes(boxes_);  // a seleção acompanha o rato sem esperar pelo motor
    document_.setNodeValues(id, QJsonObject{{"x", qRound(at.x())}, {"y", qRound(at.y())}});
  });
  connect(stage_, &StageView::resized, this, [this](const QString& id, const QRectF& rect) {
    const int left = qRound(rect.left()), top = qRound(rect.top());
    const int width = qMax(1, qRound(rect.right()) - left), height = qMax(1, qRound(rect.bottom()) - top);
    for (StageBox& box : boxes_)
      if (box.id == id) box.rect = QRectF(left, top, width, height);
    stage_->setBoxes(boxes_);
    document_.setNodeValues(id, QJsonObject{{"x", left}, {"y", top}, {"width", width}, {"height", height}});
  });
  connect(stage_, &StageView::dragFinished, this, [this] {
    if (dragging_) document_.endGroup();
    dragging_ = false;
  });
  connect(stage_, &StageView::nudged, this, [this](int dx, int dy) {
    const QJsonObject node = document_.node(document_.selected());
    if (node.isEmpty()) return;
    document_.setNodeValues(document_.selected(), QJsonObject{{"x", node.value(QStringLiteral("x")).toDouble() + dx}, {"y", node.value(QStringLiteral("y")).toDouble() + dy}});
  });
  connect(stage_, &StageView::deleteRequested, this, [this] { removeSelected(); });
  return column;
}

QWidget* EditorPage::buildSide() {
  auto* panel = ui::panel();
  panel->setFixedWidth(350);
  auto* layout = new QVBoxLayout(panel);
  layout->setContentsMargins(12, 12, 12, 12);
  layout->setSpacing(8);

  layout->addWidget(ui::label(QStringLiteral("ELEMENTOS"), "section"));
  auto* add = new QHBoxLayout;
  add->setSpacing(6);
  const auto addButton = [&](const QString& text, const QString& name, const QString& kind) {
    QPushButton* button = smallButton(text, name);
    add->addWidget(button);
    connect(button, &QPushButton::clicked, this, [this, kind] { kind == QLatin1String("image") ? addImage() : kind == QLatin1String("video") ? addVideo() : addNode(kind); });
  };
  addButton(QStringLiteral("+ Texto"), QStringLiteral("addTextButton"), QStringLiteral("text"));
  addButton(QStringLiteral("+ Retângulo"), QStringLiteral("addRectButton"), QStringLiteral("rect"));
  addButton(QStringLiteral("+ Elipse"), QStringLiteral("addEllipseButton"), QStringLiteral("ellipse"));
  addButton(QStringLiteral("+ Imagem"), QStringLiteral("addImageButton"), QStringLiteral("image"));
  addButton(QStringLiteral("+ Vídeo"), QStringLiteral("addVideoButton"), QStringLiteral("video"));
  layout->addLayout(add);

  layers_ = new QListWidget;
  layers_->setObjectName(QStringLiteral("layers"));
  layers_->setFixedHeight(170);
  layers_->setToolTip(QStringLiteral("Os elementos da cena: o de cima da lista fica por cima no ecrã"));
  layout->addWidget(layers_);

  auto* order = new QHBoxLayout;
  order->setSpacing(6);
  upButton_ = smallButton(QStringLiteral("Subir"), QStringLiteral("upButton"), QStringLiteral("Trazer para a frente"));
  downButton_ = smallButton(QStringLiteral("Descer"), QStringLiteral("downButton"), QStringLiteral("Mandar para trás"));
  duplicateButton_ = smallButton(QStringLiteral("Duplicar"), QStringLiteral("duplicateButton"));
  hideButton_ = smallButton(QStringLiteral("Esconder"), QStringLiteral("hideButton"), QStringLiteral("Esconder o elemento sem o apagar"));
  deleteButton_ = smallButton(QStringLiteral("Apagar"), QStringLiteral("deleteButton"), QStringLiteral("Delete"));
  for (QPushButton* button : {upButton_, downButton_, duplicateButton_, hideButton_, deleteButton_}) order->addWidget(button);
  layout->addLayout(order);

  connect(layers_, &QListWidget::currentItemChanged, this, [this](QListWidgetItem* item) {
    if (!filling_) document_.select(item ? item->data(Qt::UserRole).toString() : QString());
  });
  connect(upButton_, &QPushButton::clicked, this, [this] { moveSelected(1); });
  connect(downButton_, &QPushButton::clicked, this, [this] { moveSelected(-1); });
  connect(duplicateButton_, &QPushButton::clicked, this, [this] { document_.duplicateNode(document_.selected()); });
  connect(hideButton_, &QPushButton::clicked, this, [this] { toggleVisible(); });
  connect(deleteButton_, &QPushButton::clicked, this, [this] { removeSelected(); });

  auto* tabRow = new QHBoxLayout;
  tabRow->setSpacing(6);
  tabs_ = new QStackedWidget;
  const auto addTab = [&](const QString& text, const QString& name, QWidget* page) {
    QPushButton* button = smallButton(text, name);
    button->setCheckable(true);
    tabRow->addWidget(button);
    const int index = tabs_->addWidget(scrolled(page));
    tabButtons_.append(button);
    connect(button, &QPushButton::clicked, this, [this, index] {
      tabs_->setCurrentIndex(index);
      for (int i = 0; i < tabButtons_.size(); i++) tabButtons_[i]->setChecked(i == index);
    });
  };
  addTab(QStringLiteral("Propriedades"), QStringLiteral("propertiesTab"), buildProperties());
  addTab(QStringLiteral("Animação"), QStringLiteral("animationTab"), buildAnimation());
  addTab(QStringLiteral("Cena e campos"), QStringLiteral("sceneTab"), buildSceneTab());
  tabButtons_.first()->setChecked(true);
  layout->addSpacing(4);
  layout->addLayout(tabRow);
  layout->addWidget(tabs_, 1);
  return panel;
}

QWidget* EditorPage::buildProperties() {
  auto* page = new QWidget;
  page->setObjectName(QStringLiteral("itemBody"));  // fundo transparente, como o painel do item em Operar
  auto* layout = new QVBoxLayout(page);
  layout->setContentsMargins(0, 6, 6, 0);
  propertiesHint_ = ui::label(QStringLiteral("Escolha um elemento no palco ou na lista para ver as suas propriedades."), "muted");
  propertiesHint_->setWordWrap(true);
  layout->addWidget(propertiesHint_);

  propertiesBody_ = new QWidget;
  propertiesBody_->setObjectName(QStringLiteral("itemBody"));
  propertiesForm_ = new QFormLayout(propertiesBody_);
  propertiesForm_->setContentsMargins(0, 0, 0, 0);
  propertiesForm_->setVerticalSpacing(6);
  QFormLayout* form = propertiesForm_;

  nameEdit_ = new QLineEdit;
  nameEdit_->setObjectName(QStringLiteral("nameEdit"));
  nameEdit_->setPlaceholderText(QStringLiteral("O nome na lista de elementos"));
  form->addRow(QStringLiteral("Nome"), nameEdit_);
  textEdit_ = new QLineEdit;
  textEdit_->setObjectName(QStringLiteral("textEdit"));
  form->addRow(QStringLiteral("Texto"), textEdit_);
  fieldCombo_ = new QComboBox;
  fieldCombo_->setObjectName(QStringLiteral("fieldCombo"));
  fieldCombo_->setToolTip(QStringLiteral("Ligado a um campo, o texto é o que o operador escrever nesse campo"));
  form->addRow(QStringLiteral("Campo"), fieldCombo_);

  xSpin_ = numberBox(QStringLiteral("xSpin"), -100000, 100000);
  ySpin_ = numberBox(QStringLiteral("ySpin"), -100000, 100000);
  widthSpin_ = numberBox(QStringLiteral("widthSpin"), 0, 100000);
  heightSpin_ = numberBox(QStringLiteral("heightSpin"), 0, 100000);
  form->addRow(QStringLiteral("X"), xSpin_);
  form->addRow(QStringLiteral("Y"), ySpin_);
  form->addRow(QStringLiteral("Largura"), widthSpin_);
  form->addRow(QStringLiteral("Altura"), heightSpin_);

  const auto colorRow = [this](QLineEdit*& edit, const QString& name, const QString& key) {
    auto* row = new QWidget;
    row->setObjectName(QStringLiteral("itemBody"));
    auto* rowLayout = new QHBoxLayout(row);
    rowLayout->setContentsMargins(0, 0, 0, 0);
    rowLayout->setSpacing(6);
    edit = new QLineEdit;
    edit->setObjectName(name);
    edit->setPlaceholderText(QStringLiteral("#RRGGBB"));
    QPushButton* pick = smallButton(QStringLiteral("Escolher…"), QString());
    rowLayout->addWidget(edit, 1);
    rowLayout->addWidget(pick);
    QLineEdit* target = edit;
    connect(target, &QLineEdit::editingFinished, this, [this, target, key] { applyColor(target, key); });
    connect(pick, &QPushButton::clicked, this, [this, target, key] { pickColor(target, key); });
    return row;
  };
  fillRow_ = colorRow(fillEdit_, QStringLiteral("fillEdit"), QStringLiteral("fill"));
  form->addRow(QStringLiteral("Cor"), fillRow_);
  radiusSpin_ = numberBox(QStringLiteral("radiusSpin"), 0, 10000);
  form->addRow(QStringLiteral("Cantos"), radiusSpin_);

  fontCombo_ = new QComboBox;
  fontCombo_->setObjectName(QStringLiteral("fontCombo"));
  fontCombo_->setEditable(true);
  fontCombo_->setInsertPolicy(QComboBox::NoInsert);
  fontCombo_->addItems(QFontDatabase::families());
  form->addRow(QStringLiteral("Tipo de letra"), fontCombo_);
  fontSizeSpin_ = numberBox(QStringLiteral("fontSizeSpin"), 1, 2000);
  form->addRow(QStringLiteral("Tamanho"), fontSizeSpin_);
  weightCombo_ = new QComboBox;
  weightCombo_->setObjectName(QStringLiteral("weightCombo"));
  const QList<QPair<QString, int>> weights{{QStringLiteral("Fino"), 100},      {QStringLiteral("Extraleve"), 200}, {QStringLiteral("Leve"), 300},
                                           {QStringLiteral("Normal"), 400},    {QStringLiteral("Médio"), 500},     {QStringLiteral("Seminegro"), 600},
                                           {QStringLiteral("Negro"), 700},     {QStringLiteral("Extranegro"), 800}, {QStringLiteral("Preto"), 900}};
  for (const auto& weight : weights) weightCombo_->addItem(weight.first, weight.second);
  form->addRow(QStringLiteral("Peso"), weightCombo_);
  colorRow_ = colorRow(colorEdit_, QStringLiteral("colorEdit"), QStringLiteral("color"));
  form->addRow(QStringLiteral("Cor do texto"), colorRow_);
  alignCombo_ = new QComboBox;
  alignCombo_->setObjectName(QStringLiteral("alignCombo"));
  alignCombo_->addItem(QStringLiteral("À esquerda"), QStringLiteral("left"));
  alignCombo_->addItem(QStringLiteral("Ao centro"), QStringLiteral("center"));
  alignCombo_->addItem(QStringLiteral("À direita"), QStringLiteral("right"));
  form->addRow(QStringLiteral("Alinhamento"), alignCombo_);
  maxWidthSpin_ = numberBox(QStringLiteral("maxWidthSpin"), 0, 100000);
  maxWidthSpin_->setSpecialValueText(QStringLiteral("Sem limite"));
  maxWidthSpin_->setToolTip(QStringLiteral("Um texto mais largo do que isto aperta-se até caber"));
  form->addRow(QStringLiteral("Largura máxima"), maxWidthSpin_);
  marqueeSpin_ = numberBox(QStringLiteral("marqueeSpin"), 0, 5000, 0, QStringLiteral(" px/s"));
  marqueeSpin_->setSpecialValueText(QStringLiteral("Parado"));
  marqueeSpin_->setToolTip(QStringLiteral("Faz o texto correr, da direita para a esquerda, dentro da largura máxima (que tem de estar definida)"));
  form->addRow(QStringLiteral("Rolar"), marqueeSpin_);

  fileRow_ = new QWidget;
  fileRow_->setObjectName(QStringLiteral("itemBody"));
  auto* fileLayout = new QHBoxLayout(fileRow_);
  fileLayout->setContentsMargins(0, 0, 0, 0);
  fileLabel_ = ui::label(QString(), "muted");
  fileLabel_->setObjectName(QStringLiteral("fileLabel"));
  fileLayout->addWidget(fileLabel_, 1);
  form->addRow(QStringLiteral("Ficheiro"), fileRow_);

  loopCheck_ = new QCheckBox(QStringLiteral("Repetir em ciclo"));
  loopCheck_->setObjectName(QStringLiteral("loopCheck"));
  form->addRow(QStringLiteral("Vídeo"), loopCheck_);
  endCombo_ = new QComboBox;
  endCombo_->setObjectName(QStringLiteral("endCombo"));
  endCombo_->addItem(QStringLiteral("Fica no último frame"), QStringLiteral("hold"));
  endCombo_->addItem(QStringLiteral("Desaparece"), QStringLiteral("hide"));
  endCombo_->setToolTip(QStringLiteral("O que o vídeo faz ao chegar ao fim, se não repetir"));
  form->addRow(QStringLiteral("No fim"), endCombo_);
  fpsSpin_ = numberBox(QStringLiteral("fpsSpin"), 1, 240, 2, QStringLiteral(" fps"));
  fpsSpin_->setToolTip(QStringLiteral("A cadência de uma sequência de imagens; um vídeo traz a sua"));
  form->addRow(QStringLiteral("Cadência"), fpsSpin_);
  opacitySpin_ = new QSpinBox;
  opacitySpin_->setObjectName(QStringLiteral("opacitySpin"));
  opacitySpin_->setRange(0, 100);
  opacitySpin_->setSuffix(QStringLiteral(" %"));
  opacitySpin_->setKeyboardTracking(false);
  form->addRow(QStringLiteral("Opacidade"), opacitySpin_);
  layout->addWidget(propertiesBody_);
  layout->addStretch();

  connect(nameEdit_, &QLineEdit::editingFinished, this, [this] { setSelectedValue(QStringLiteral("name"), nameEdit_->text().trimmed().isEmpty() ? QJsonValue() : QJsonValue(nameEdit_->text().trimmed())); });
  connect(textEdit_, &QLineEdit::editingFinished, this, [this] {
    if (filling_) return;
    // Num texto ligado a um campo, o que se escreve aqui é o texto com que o campo começa.
    const QString bound = document_.node(document_.selected()).value(QStringLiteral("field")).toString();
    if (bound.isEmpty()) setSelectedValue(QStringLiteral("text"), textEdit_->text());
    else document_.setFieldValue(bound, QStringLiteral("default"), textEdit_->text());
  });
  connect(fieldCombo_, &QComboBox::activated, this, [this](int index) {
    if (!filling_) document_.setNodeField(document_.selected(), fieldCombo_->itemData(index).toString());
  });
  connect(xSpin_, &QDoubleSpinBox::valueChanged, this, [this](double value) { setSelectedValue(QStringLiteral("x"), value); });
  connect(ySpin_, &QDoubleSpinBox::valueChanged, this, [this](double value) { setSelectedValue(QStringLiteral("y"), value); });
  connect(widthSpin_, &QDoubleSpinBox::valueChanged, this, [this](double value) { setSelectedValue(QStringLiteral("width"), value); });
  connect(heightSpin_, &QDoubleSpinBox::valueChanged, this, [this](double value) { setSelectedValue(QStringLiteral("height"), value); });
  connect(radiusSpin_, &QDoubleSpinBox::valueChanged, this, [this](double value) { setSelectedValue(QStringLiteral("radius"), value); });
  const auto font = [this] {
    const QString family = fontCombo_->currentText().trimmed();
    if (!family.isEmpty()) setSelectedValue(QStringLiteral("fontFamily"), family);
  };
  connect(fontCombo_, &QComboBox::activated, this, font);
  connect(fontCombo_->lineEdit(), &QLineEdit::editingFinished, this, font);
  connect(fontSizeSpin_, &QDoubleSpinBox::valueChanged, this, [this](double value) { setSelectedValue(QStringLiteral("fontSize"), value); });
  connect(weightCombo_, &QComboBox::activated, this, [this](int index) { setSelectedValue(QStringLiteral("fontWeight"), weightCombo_->itemData(index).toInt()); });
  connect(alignCombo_, &QComboBox::activated, this, [this](int index) { setSelectedValue(QStringLiteral("align"), alignCombo_->itemData(index).toString()); });
  connect(maxWidthSpin_, &QDoubleSpinBox::valueChanged, this, [this](double value) {
    setSelectedValue(QStringLiteral("maxWidth"), value > 0 ? QJsonValue(value) : QJsonValue());
    if (filling_) return;
    marqueeSpin_->setEnabled(value > 0);
    if (value <= 0 && marqueeSpin_->value() > 0) marqueeSpin_->setValue(0);  // o texto só corre dentro de uma largura: sem ela, pára
  });
  connect(marqueeSpin_, &QDoubleSpinBox::valueChanged, this, [this](double value) { setSelectedValue(QStringLiteral("marquee"), value > 0 ? QJsonValue(value) : QJsonValue()); });
  connect(loopCheck_, &QCheckBox::toggled, this, [this](bool on) { setSelectedValue(QStringLiteral("loop"), on ? QJsonValue(true) : QJsonValue()); });
  connect(endCombo_, &QComboBox::activated, this, [this](int index) {
    const QString end = endCombo_->itemData(index).toString();
    setSelectedValue(QStringLiteral("end"), end == QLatin1String("hold") ? QJsonValue() : QJsonValue(end));
  });
  connect(fpsSpin_, &QDoubleSpinBox::valueChanged, this, [this](double value) { setSelectedValue(QStringLiteral("fps"), qFuzzyCompare(value, 25.0) ? QJsonValue() : QJsonValue(value)); });
  connect(opacitySpin_, &QSpinBox::valueChanged, this, [this](int value) { setSelectedValue(QStringLiteral("opacity"), value >= 100 ? QJsonValue() : QJsonValue(value / 100.0)); });
  return page;
}

QWidget* EditorPage::buildAnimation() {
  auto* page = new QWidget;
  page->setObjectName(QStringLiteral("itemBody"));
  auto* layout = new QVBoxLayout(page);
  layout->setContentsMargins(0, 6, 6, 0);
  layout->setSpacing(8);
  animationTitle_ = ui::label(QString(), "muted");
  animationTitle_->setObjectName(QStringLiteral("animationTitle"));
  animationTitle_->setWordWrap(true);
  layout->addWidget(animationTitle_);

  for (const QString& segment : {QStringLiteral("in"), QStringLiteral("out")}) {
    const bool entering = segment == QLatin1String("in");
    layout->addWidget(ui::label(entering ? QStringLiteral("ENTRADA") : QStringLiteral("SAÍDA"), "section"));
    auto* form = new QFormLayout;
    form->setVerticalSpacing(6);
    AnimationRow row;
    const QString prefix = entering ? QStringLiteral("in") : QStringLiteral("out");
    row.preset = new QComboBox;
    row.preset->setObjectName(prefix + QStringLiteral("Preset"));
    for (const animation::Preset& preset : animation::presetsFor(segment)) row.preset->addItem(preset.label, preset.id);
    row.duration = numberBox(prefix + QStringLiteral("Duration"), 0.02, 600, 2, QStringLiteral(" s"));
    row.duration->setSingleStep(0.05);
    row.delay = numberBox(prefix + QStringLiteral("Delay"), 0, 600, 2, QStringLiteral(" s"));
    row.delay->setSingleStep(0.05);
    row.ease = new QComboBox;
    row.ease->setObjectName(prefix + QStringLiteral("Ease"));
    for (const animation::Preset& ease : animation::easings()) row.ease->addItem(ease.label, ease.id);
    row.distance = numberBox(prefix + QStringLiteral("Distance"), 0, 10000, 0, QStringLiteral(" px"));
    row.distance->setToolTip(QStringLiteral("Quanto o elemento desliza"));
    form->addRow(QStringLiteral("Tipo"), row.preset);
    form->addRow(QStringLiteral("Duração"), row.duration);
    form->addRow(QStringLiteral("Atraso"), row.delay);
    form->addRow(QStringLiteral("Curva"), row.ease);
    form->addRow(QStringLiteral("Distância"), row.distance);
    layout->addLayout(form);
    animation_.insert(segment, row);

    connect(row.preset, &QComboBox::activated, this, [this, segment] { applyAnimation(segment); });
    connect(row.ease, &QComboBox::activated, this, [this, segment] { applyAnimation(segment); });
    for (QDoubleSpinBox* box : {row.duration, row.delay, row.distance}) connect(box, &QDoubleSpinBox::valueChanged, this, [this, segment] { applyAnimation(segment); });
  }
  layout->addStretch();
  return page;
}

QWidget* EditorPage::buildSceneTab() {
  auto* page = new QWidget;
  page->setObjectName(QStringLiteral("itemBody"));
  auto* layout = new QVBoxLayout(page);
  layout->setContentsMargins(0, 6, 6, 0);
  layout->setSpacing(8);
  auto* form = new QFormLayout;
  form->setVerticalSpacing(6);
  sceneNameEdit_ = new QLineEdit;
  sceneNameEdit_->setObjectName(QStringLiteral("sceneNameEdit"));
  sceneWidthSpin_ = new QSpinBox;
  sceneWidthSpin_->setObjectName(QStringLiteral("sceneWidthSpin"));
  sceneHeightSpin_ = new QSpinBox;
  sceneHeightSpin_->setObjectName(QStringLiteral("sceneHeightSpin"));
  for (QSpinBox* box : {sceneWidthSpin_, sceneHeightSpin_}) {
    box->setRange(smartcg::kMinSceneSide, smartcg::kMaxSceneSide);
    box->setSuffix(QStringLiteral(" px"));
    box->setKeyboardTracking(false);
  }
  sceneLayerSpin_ = new QSpinBox;
  sceneLayerSpin_->setObjectName(QStringLiteral("sceneLayerSpin"));
  sceneLayerSpin_->setRange(1, smartcg::kMaxLayers);
  sceneLayerSpin_->setKeyboardTracking(false);
  sceneLayerSpin_->setToolTip(QStringLiteral("A camada em que um item novo desta cena entra"));
  form->addRow(QStringLiteral("Nome"), sceneNameEdit_);
  form->addRow(QStringLiteral("Largura"), sceneWidthSpin_);
  form->addRow(QStringLiteral("Altura"), sceneHeightSpin_);
  form->addRow(QStringLiteral("Camada"), sceneLayerSpin_);
  layout->addLayout(form);

  layout->addWidget(ui::label(QStringLiteral("CAMPOS"), "section"));
  auto* hint = ui::label(QStringLiteral("O que o operador preenche em cada item: o título do campo e o texto com que começa."), "muted");
  hint->setWordWrap(true);
  layout->addWidget(hint);
  fieldsLayout_ = new QVBoxLayout;
  fieldsLayout_->setSpacing(6);
  layout->addLayout(fieldsLayout_);
  addFieldButton_ = new QPushButton(QStringLiteral("Juntar campo"));
  addFieldButton_->setObjectName(QStringLiteral("addFieldButton"));
  layout->addWidget(addFieldButton_);
  layout->addStretch();

  connect(sceneNameEdit_, &QLineEdit::editingFinished, this, [this] {
    const QString name = sceneNameEdit_->text().trimmed();
    if (!filling_ && !name.isEmpty()) document_.setSceneValue(QStringLiteral("name"), name);
    else refreshSceneTab();  // uma cena sem nome não se grava: volta o que estava
  });
  connect(sceneWidthSpin_, &QSpinBox::valueChanged, this, [this](int value) {
    if (!filling_) document_.setSceneValue(QStringLiteral("width"), value);
  });
  connect(sceneHeightSpin_, &QSpinBox::valueChanged, this, [this](int value) {
    if (!filling_) document_.setSceneValue(QStringLiteral("height"), value);
  });
  connect(sceneLayerSpin_, &QSpinBox::valueChanged, this, [this](int value) {
    if (!filling_) document_.setSceneValue(QStringLiteral("defaultLayer"), value);
  });
  connect(addFieldButton_, &QPushButton::clicked, this, [this] { document_.addField(QStringLiteral("Campo %1").arg(document_.fields().size() + 1)); });
  return page;
}

// ---------------------------------------------------------------------------------------------- cenas

QString EditorPage::sceneName() const {
  const QString name = document_.scene().value(QStringLiteral("name")).toString();
  return name.isEmpty() ? document_.id() : name;
}

void EditorPage::showScenes(const QJsonArray& scenes) {
  scenes_ = scenes;
  const QSignalBlocker blocker(sceneList_);
  sceneList_->clear();
  for (const auto& entry : scenes) {
    const QJsonObject scene = entry.toObject();
    const QString id = scene.value(QStringLiteral("id")).toString();
    const QString name = scene.value(QStringLiteral("name")).toString();
    auto* item = new QListWidgetItem(name.isEmpty() ? id : name, sceneList_);
    item->setData(Qt::UserRole, id);
    item->setToolTip(QStringLiteral("%1 × %2").arg(scene.value(QStringLiteral("width")).toInt()).arg(scene.value(QStringLiteral("height")).toInt()));
  }
  selectOpenScene();
}

void EditorPage::selectOpenScene() {
  const QSignalBlocker blocker(sceneList_);
  sceneList_->setCurrentItem(nullptr);
  for (int row = 0; row < sceneList_->count(); row++)
    if (sceneList_->item(row)->data(Qt::UserRole).toString() == document_.id() && document_.isOpen()) sceneList_->setCurrentRow(row);
}

void EditorPage::openScene(const QString& id) {
  leaveScene([this, id] { loadScene(id); });
}

// Antes de trocar de cena: o que fazer às alterações por gravar. `then` só corre se se puder sair.
void EditorPage::leaveScene(std::function<void()> then) {
  if (!document_.dirty()) {
    then();
    return;
  }
  switch (askUnsaved(sceneName())) {
    case Unsaved::Save: save(std::move(then)); break;
    case Unsaved::Discard: then(); break;
    case Unsaved::Cancel: break;
  }
}

void EditorPage::loadScene(const QString& id) {
  client_->requestScene(id, guarded([this, id](const QJsonObject& scene) {
    document_.load(id, scene);
    selectOpenScene();
  }));
}

void EditorPage::save(std::function<void()> then) {
  if (!document_.isOpen()) return;
  commitFocusedEdit();
  if (!document_.dirty()) {
    if (then) then();
    return;
  }
  const QString id = document_.id();
  const QJsonObject scene = document_.scene();
  client_->sceneCommand(QJsonObject{{"command", "save"}, {"id", id}, {"scene", scene}}, guarded([this, id, scene, then = std::move(then)](const QJsonObject&) {
    if (document_.id() == id) document_.markSaved(scene);
    client_->requestScenes();  // o nome pode ter mudado
    if (then) then();
  }));
}

// Um texto que ainda está a ser escrito num campo conta para o que se vai gravar.
void EditorPage::commitFocusedEdit() {
  QWidget* focused = QApplication::focusWidget();
  if (focused && focused != this && isAncestorOf(focused) && focused != stage_) focused->clearFocus();
}

void EditorPage::newScene() {
  // A lista de presets vem do motor; quem escolhe vê as miniaturas e dá o nome à cena.
  client_->requestPresets(guarded([this](const QJsonObject& reply) {
    const NewScene choice = chooseNewScene(reply.value(QStringLiteral("presets")).toArray());
    if (choice.name.isEmpty()) return;
    leaveScene([this, choice] {
      QJsonObject body{{"command", "create"}, {"name", choice.name}};
      if (!choice.presetId.isEmpty()) body.insert(QStringLiteral("preset"), choice.presetId);
      client_->sceneCommand(body, guarded([this](const QJsonObject& created) {
        client_->requestScenes();
        loadScene(created.value(QStringLiteral("id")).toString());
      }));
    });
  }));
}

void EditorPage::duplicateScene() {
  if (!document_.isOpen()) return;
  const QString id = document_.id();
  leaveScene([this, id] {
    client_->sceneCommand(QJsonObject{{"command", "duplicate"}, {"id", id}}, guarded([this](const QJsonObject& reply) {
      client_->requestScenes();
      loadScene(reply.value(QStringLiteral("id")).toString());
    }));
  });
}

void EditorPage::deleteScene() {
  if (!document_.isOpen()) return;
  const QString id = document_.id();
  if (!confirm(QStringLiteral("Apagar a cena «%1»?\n\nOs itens dos alinhamentos que a usam deixam de poder entrar. Nada é destruído: a cena vai para a pasta \"lixo\", dentro da pasta de trabalho.").arg(sceneName())))
    return;
  client_->sceneCommand(QJsonObject{{"command", "delete"}, {"id", id}}, guarded([this, id](const QJsonObject&) {
    if (document_.id() == id) {
      document_.close();
      client_->editorClear();
    }
    client_->requestScenes();
  }));
}

bool EditorPage::confirmClose() {
  commitFocusedEdit();
  if (!document_.dirty()) return true;
  switch (askUnsaved(sceneName())) {
    case Unsaved::Discard: return true;
    case Unsaved::Cancel: return false;
    case Unsaved::Save: break;
  }
  // Gravar é um pedido ao motor: espera-se pela resposta antes de deixar fechar.
  const auto saved = std::make_shared<bool>(false);
  save([saved] { *saved = true; });
  QElapsedTimer wait;
  wait.start();
  while (!*saved && client_->pendingCommands() > 0 && wait.elapsed() < 5000) QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
  return *saved;
}

// ---------------------------------------------------------------------------------------------- o documento mudou

void EditorPage::documentChanged() {
  // Qualquer alteração pára a animação que estivesse a passar: o palco volta à permanência.
  playTimer_.stop();
  playSegment_.clear();
  playTime_ = 0;
  if (!document_.isOpen()) {
    boxes_.clear();
    stage_->setBoxes({});
    stage_->clearImage();
    status_->clear();
  }
  refreshLayers();
  refreshProperties();
  refreshAnimation();
  refreshSceneTab();
  refreshButtons();
  refreshStageMessage();
  sendStage();
}

void EditorPage::selectionChanged() {
  stage_->setSelected(document_.selected());
  refreshLayers();
  refreshProperties();
  refreshAnimation();
  refreshButtons();
}

QString EditorPage::nodeLabel(const QJsonObject& node) const {
  const QString kind = node.value(QStringLiteral("kind")).toString();
  QString label = node.value(QStringLiteral("name")).toString();
  if (label.isEmpty() && kind == QLatin1String("text")) {
    // Um texto ligado a um campo chama-se como o campo.
    const QString field = node.value(QStringLiteral("field")).toString();
    for (const auto& entry : document_.fields())
      if (!field.isEmpty() && entry.toObject().value(QStringLiteral("id")).toString() == field) label = entry.toObject().value(QStringLiteral("title")).toString();
    if (label.isEmpty()) label = node.value(QStringLiteral("text")).toString();
  }
  if (label.isEmpty() && (kind == QLatin1String("image") || kind == QLatin1String("video"))) label = QFileInfo(node.value(QStringLiteral("file")).toString()).fileName();
  if (label.isEmpty()) label = node.value(QStringLiteral("id")).toString();
  const QString mark = kind == QLatin1String("text") ? QStringLiteral("T") : kind == QLatin1String("image") ? QStringLiteral("▣") : kind == QLatin1String("video") ? QStringLiteral("▶") : kind == QLatin1String("ellipse") ? QStringLiteral("◯") : QStringLiteral("▭");
  return QStringLiteral("%1   %2%3").arg(mark, label, node.value(QStringLiteral("visible")).toBool(true) ? QString() : QStringLiteral("   (escondido)"));
}

void EditorPage::refreshLayers() {
  filling_ = true;
  const QJsonArray nodes = document_.nodes();
  // O de cima da lista é o último a ser desenhado.
  if (layers_->count() != nodes.size()) {
    layers_->clear();
    for (qsizetype i = 0; i < nodes.size(); i++) layers_->addItem(new QListWidgetItem);
  }
  int selectedRow = -1;
  for (qsizetype i = 0; i < nodes.size(); i++) {
    const QJsonObject node = nodes[nodes.size() - 1 - i].toObject();
    QListWidgetItem* item = layers_->item(static_cast<int>(i));
    const QString id = node.value(QStringLiteral("id")).toString(), label = nodeLabel(node);
    if (item->text() != label) item->setText(label);
    item->setData(Qt::UserRole, id);
    item->setForeground(node.value(QStringLiteral("visible")).toBool(true) ? QColor(0xF1, 0xEE, 0xEA) : QColor(0x8C, 0x86, 0x7E));
    if (id == document_.selected()) selectedRow = static_cast<int>(i);
  }
  if (layers_->currentRow() != selectedRow) layers_->setCurrentRow(selectedRow);
  filling_ = false;
}

void EditorPage::refreshProperties() {
  const QJsonObject node = document_.node(document_.selected());
  propertiesHint_->setVisible(node.isEmpty());
  propertiesBody_->setVisible(!node.isEmpty());
  if (node.isEmpty()) return;
  filling_ = true;
  const QString kind = node.value(QStringLiteral("kind")).toString();
  const bool text = kind == QLatin1String("text"), image = kind == QLatin1String("image"), video = kind == QLatin1String("video"), rect = kind == QLatin1String("rect"), ellipse = kind == QLatin1String("ellipse");
  QFormLayout* form = propertiesForm_;
  for (QWidget* widget : {static_cast<QWidget*>(textEdit_), static_cast<QWidget*>(fieldCombo_), static_cast<QWidget*>(fontCombo_), static_cast<QWidget*>(fontSizeSpin_),
                          static_cast<QWidget*>(weightCombo_), colorRow_, static_cast<QWidget*>(alignCombo_), static_cast<QWidget*>(maxWidthSpin_), static_cast<QWidget*>(marqueeSpin_)})
    form->setRowVisible(widget, text);
  form->setRowVisible(widthSpin_, !text);
  form->setRowVisible(heightSpin_, !text);
  form->setRowVisible(fillRow_, rect || ellipse);
  form->setRowVisible(radiusSpin_, rect);
  form->setRowVisible(fileRow_, image || video);
  form->setRowVisible(loopCheck_, video);
  form->setRowVisible(endCombo_, video);
  const QString videoFile = node.value(QStringLiteral("file")).toString();
  form->setRowVisible(fpsSpin_, video && !videoFile.endsWith(QLatin1String(".mov"), Qt::CaseInsensitive));  // só as sequências

  setText(nameEdit_, node.value(QStringLiteral("name")).toString());
  setNumber(xSpin_, node.value(QStringLiteral("x")).toDouble());
  setNumber(ySpin_, node.value(QStringLiteral("y")).toDouble());
  setNumber(opacitySpin_, qRound(node.value(QStringLiteral("opacity")).toDouble(1) * 100));
  if (!text) {
    setNumber(widthSpin_, node.value(QStringLiteral("width")).toDouble());
    setNumber(heightSpin_, node.value(QStringLiteral("height")).toDouble());
    // Uma imagem sem tamanho dado aparece no tamanho que tem.
    widthSpin_->setSpecialValueText(image ? QStringLiteral("O da imagem") : video ? QStringLiteral("O do vídeo") : QString());
    heightSpin_->setSpecialValueText(image ? QStringLiteral("O da imagem") : video ? QStringLiteral("O do vídeo") : QString());
  }
  if (rect || ellipse) setText(fillEdit_, node.value(QStringLiteral("fill")).toString(QStringLiteral("#000000")).toUpper());
  if (rect) setNumber(radiusSpin_, node.value(QStringLiteral("radius")).toDouble());
  if (image || video) fileLabel_->setText(QFileInfo(node.value(QStringLiteral("file")).toString()).fileName());
  if (video) {
    loopCheck_->setChecked(node.value(QStringLiteral("loop")).toBool(false));
    selectData(endCombo_, node.value(QStringLiteral("end")).toString(QStringLiteral("hold")));
    setNumber(fpsSpin_, node.value(QStringLiteral("fps")).toDouble(25));
  }
  if (text) {
    const QString bound = node.value(QStringLiteral("field")).toString();
    setText(textEdit_, bound.isEmpty() ? node.value(QStringLiteral("text")).toString() : document_.field(bound).value(QStringLiteral("default")).toString());
    textEdit_->setToolTip(bound.isEmpty() ? QString() : QStringLiteral("O texto com que o campo começa num item novo"));
    // Os campos da cena, mais "nenhum".
    QStringList shown;
    for (int i = 0; i < fieldCombo_->count(); i++) shown.append(fieldCombo_->itemData(i).toString() + QLatin1Char('=') + fieldCombo_->itemText(i));
    QStringList labels;
    labels.append(QStringLiteral("=Nenhum (texto fixo)"));
    for (const auto& entry : document_.fields()) labels.append(entry.toObject().value(QStringLiteral("id")).toString() + QLatin1Char('=') + entry.toObject().value(QStringLiteral("title")).toString());
    if (shown != labels) {
      fieldCombo_->clear();
      for (const QString& label : labels) fieldCombo_->addItem(label.section(QLatin1Char('='), 1), label.section(QLatin1Char('='), 0, 0));
    }
    selectData(fieldCombo_, node.value(QStringLiteral("field")).toString());
    const QString family = node.value(QStringLiteral("fontFamily")).toString(QStringLiteral("Arial"));
    if (fontCombo_->currentText() != family) fontCombo_->setCurrentText(family);
    setNumber(fontSizeSpin_, node.value(QStringLiteral("fontSize")).toDouble(48));
    const int weight = qBound(100, qRound(node.value(QStringLiteral("fontWeight")).toInt(400) / 100.0) * 100, 900);
    selectData(weightCombo_, weight);
    setText(colorEdit_, node.value(QStringLiteral("color")).toString(QStringLiteral("#FFFFFF")).toUpper());
    selectData(alignCombo_, node.value(QStringLiteral("align")).toString(QStringLiteral("left")));
    setNumber(maxWidthSpin_, node.value(QStringLiteral("maxWidth")).toDouble());
    setNumber(marqueeSpin_, node.value(QStringLiteral("marquee")).toDouble());
    marqueeSpin_->setEnabled(node.value(QStringLiteral("maxWidth")).toDouble() > 0);
  }
  filling_ = false;
}

void EditorPage::refreshAnimation() {
  filling_ = true;
  const QString target = animationTarget();
  animationTitle_->setText(target == QLatin1String("*") ? QStringLiteral("A animação da cena inteira. Escolha um elemento para o animar à parte.")
                                                        : QStringLiteral("A animação do elemento escolhido. Clique fora dos elementos, no palco, para animar a cena inteira."));
  for (const QString& segment : {QStringLiteral("in"), QStringLiteral("out")}) {
    const AnimationRow& row = animation_[segment];
    const QJsonObject choice = animation::choiceOf(document_.scene(), target, segment);
    const QString preset = choice.value(QStringLiteral("preset")).toString();
    const bool custom = preset == QLatin1String("custom");
    // Uma animação escrita à mão aparece na lista só enquanto for a escolhida.
    const int customIndex = row.preset->findData(QStringLiteral("custom"));
    if (custom && customIndex < 0) row.preset->addItem(QStringLiteral("Feita à mão (fica como está)"), QStringLiteral("custom"));
    if (!custom && customIndex >= 0) row.preset->removeItem(customIndex);
    selectData(row.preset, preset);
    setNumber(row.duration, choice.value(QStringLiteral("duration")).toDouble());
    setNumber(row.delay, choice.value(QStringLiteral("delay")).toDouble());
    setNumber(row.distance, choice.value(QStringLiteral("distance")).toDouble());
    selectData(row.ease, choice.value(QStringLiteral("ease")).toString());
    const bool animated = document_.isOpen() && !custom && preset != QLatin1String("none");
    row.preset->setEnabled(document_.isOpen());
    row.duration->setEnabled(animated);
    row.delay->setEnabled(animated);
    row.ease->setEnabled(animated);
    row.distance->setEnabled(animated && (preset.startsWith(QLatin1String("from-")) || preset.startsWith(QLatin1String("to-"))));
  }
  filling_ = false;
}

void EditorPage::applyAnimation(const QString& segment) {
  if (filling_ || !document_.isOpen()) return;
  const AnimationRow& row = animation_[segment];
  const QString preset = row.preset->currentData().toString();
  if (preset == QLatin1String("custom")) return;  // continua como estava
  document_.setAnimation(animationTarget(), segment,
                         QJsonObject{{"preset", preset}, {"duration", row.duration->value()}, {"delay", row.delay->value()}, {"ease", row.ease->currentData().toString()}, {"distance", row.distance->value()}});
}

void EditorPage::refreshSceneTab() {
  filling_ = true;
  const QJsonObject scene = document_.scene();
  for (QWidget* widget : {static_cast<QWidget*>(sceneNameEdit_), static_cast<QWidget*>(sceneWidthSpin_), static_cast<QWidget*>(sceneHeightSpin_), static_cast<QWidget*>(sceneLayerSpin_),
                          static_cast<QWidget*>(addFieldButton_)})
    widget->setEnabled(document_.isOpen());
  setText(sceneNameEdit_, scene.value(QStringLiteral("name")).toString());
  if (document_.isOpen()) {
    setNumber(sceneWidthSpin_, scene.value(QStringLiteral("width")).toInt(1920));
    setNumber(sceneHeightSpin_, scene.value(QStringLiteral("height")).toInt(1080));
    setNumber(sceneLayerSpin_, scene.value(QStringLiteral("defaultLayer")).toInt(10));
  }
  rebuildFieldRows();
  filling_ = false;
}

// As linhas dos campos só se refazem quando os campos são outros: quem está a escrever num não perde o cursor.
void EditorPage::rebuildFieldRows() {
  QStringList ids;
  for (const auto& entry : document_.fields()) ids.append(entry.toObject().value(QStringLiteral("id")).toString());
  const QString signature = document_.id() + QLatin1Char('|') + ids.join(QLatin1Char(','));
  if (signature != shownFields_) {
    shownFields_ = signature;
    fieldTitles_.clear();
    fieldDefaults_.clear();
    ui::clearLayout(fieldsLayout_);
    for (const QString& id : ids) {
      auto* row = new QFrame;
      row->setProperty("row", true);
      auto* rowLayout = new QVBoxLayout(row);
      rowLayout->setContentsMargins(8, 8, 8, 8);
      rowLayout->setSpacing(6);
      auto* top = new QHBoxLayout;
      auto* title = new QLineEdit;
      title->setObjectName(QStringLiteral("fieldTitle_") + id);
      title->setPlaceholderText(QStringLiteral("Título do campo"));
      QPushButton* removeButton = smallButton(QStringLiteral("Apagar"), QStringLiteral("fieldDelete_") + id);
      top->addWidget(title, 1);
      top->addWidget(removeButton);
      auto* initial = new QLineEdit;
      initial->setObjectName(QStringLiteral("fieldDefault_") + id);
      initial->setPlaceholderText(QStringLiteral("Texto com que começa"));
      rowLayout->addLayout(top);
      rowLayout->addWidget(initial);
      fieldsLayout_->addWidget(row);
      fieldTitles_.insert(id, title);
      fieldDefaults_.insert(id, initial);
      connect(title, &QLineEdit::editingFinished, this, [this, id, title] {
        if (!filling_ && !title->text().trimmed().isEmpty()) document_.setFieldValue(id, QStringLiteral("title"), title->text().trimmed());
      });
      connect(initial, &QLineEdit::editingFinished, this, [this, id, initial] {
        if (!filling_) document_.setFieldValue(id, QStringLiteral("default"), initial->text());
      });
      connect(removeButton, &QPushButton::clicked, this, [this, id] { document_.removeField(id); });
    }
  }
  for (const auto& entry : document_.fields()) {
    const QJsonObject field = entry.toObject();
    const QString id = field.value(QStringLiteral("id")).toString();
    if (QLineEdit* title = fieldTitles_.value(id)) setText(title, field.value(QStringLiteral("title")).toString());
    if (QLineEdit* initial = fieldDefaults_.value(id)) setText(initial, field.value(QStringLiteral("default")).toString());
  }
}

void EditorPage::refreshButtons() {
  const bool open = document_.isOpen();
  const int index = document_.indexOf(document_.selected());
  const bool selected = index >= 0;
  title_->setText(!open ? QStringLiteral("Editor") : document_.dirty() ? QStringLiteral("%1  ·  por gravar").arg(sceneName()) : sceneName());
  saveButton_->setEnabled(open && document_.dirty());
  undoButton_->setEnabled(document_.canUndo());
  redoButton_->setEnabled(document_.canRedo());
  playInButton_->setEnabled(open);
  playOutButton_->setEnabled(open);
  duplicateSceneButton_->setEnabled(open);
  deleteSceneButton_->setEnabled(open);
  for (QPushButton* button : findChildren<QPushButton*>(QRegularExpression(QStringLiteral("^add(Text|Rect|Ellipse|Image|Video)Button$")))) button->setEnabled(open);
  upButton_->setEnabled(selected && index < document_.nodes().size() - 1);
  downButton_->setEnabled(selected && index > 0);
  duplicateButton_->setEnabled(selected);
  deleteButton_->setEnabled(selected);
  hideButton_->setEnabled(selected);
  hideButton_->setText(selected && !document_.node(document_.selected()).value(QStringLiteral("visible")).toBool(true) ? QStringLiteral("Mostrar") : QStringLiteral("Esconder"));
}

// ---------------------------------------------------------------------------------------------- elementos

void EditorPage::setSelectedValue(const QString& key, const QJsonValue& value) {
  if (filling_ || document_.selected().isEmpty()) return;
  document_.setNodeValue(document_.selected(), key, value);
}

void EditorPage::addNode(const QString& kind) {
  if (document_.isOpen()) document_.addNode(kind);
}

void EditorPage::addImage() {
  if (!document_.isOpen()) return;
  const QString path = askImageFile();
  if (!path.isEmpty()) addImageFile(path);
}

// Copia um ficheiro para <pasta da cena>/<folder>/ e devolve o caminho relativo à cena ("assets/logo.png"); vazio se falhar
// (o motivo sai em notice). Um ficheiro igual que já lá esteja serve; outro com o mesmo nome fica com -2, -3...
QString EditorPage::copyIntoScene(const QString& folder, const QString& path, const QString& fallbackBase) {
  const QFileInfo source(path);
  const QDir target(QDir(workspace_).filePath(QStringLiteral("cenas/%1/%2").arg(document_.id(), folder)));
  if (!QDir().mkpath(target.path())) {
    Q_EMIT notice(QStringLiteral("Não consegui criar a pasta «%1» da cena.").arg(folder));
    return {};
  }
  QString base = source.completeBaseName();
  base.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_-]+")), QStringLiteral("-"));
  if (base.isEmpty() || base == QLatin1String("-")) base = fallbackBase;
  const QString extension = source.suffix().toLower();
  const auto sameContent = [&](const QString& other) {
    QFile a(path), b(other);
    return a.open(QIODevice::ReadOnly) && b.open(QIODevice::ReadOnly) && a.size() == b.size() && a.readAll() == b.readAll();
  };
  for (int n = 1; n < 1000; n++) {
    const QString candidate = n == 1 ? QStringLiteral("%1.%2").arg(base, extension) : QStringLiteral("%1-%2.%3").arg(base).arg(n).arg(extension);
    const QString destination = target.filePath(candidate);
    if (!QFile::exists(destination)) {
      if (!QFile::copy(path, destination)) {
        Q_EMIT notice(QStringLiteral("Não consegui copiar «%1» para a pasta da cena.").arg(source.fileName()));
        return {};
      }
      return folder + QLatin1Char('/') + candidate;
    }
    if (sameContent(destination)) return folder + QLatin1Char('/') + candidate;  // o mesmo ficheiro já lá está: serve
  }
  return {};
}

bool EditorPage::addImageFile(const QString& path) {
  if (!document_.isOpen()) return false;
  if (!QFileInfo(path).isFile()) {
    Q_EMIT notice(QStringLiteral("Não encontro o ficheiro «%1».").arg(path));
    return false;
  }
  // A imagem passa a viver na pasta da cena: a cena não depende de onde o ficheiro estava.
  const QString relative = copyIntoScene(QStringLiteral("assets"), path, QStringLiteral("imagem"));
  if (relative.isEmpty()) return false;
  document_.addNode(QStringLiteral("image"), QJsonObject{{"file", relative}});
  return true;
}

void EditorPage::addVideo() {
  if (!document_.isOpen()) return;
  const QString path = askVideoFile ? askVideoFile() : QString();
  if (!path.isEmpty()) addVideoFile(path);
}

bool EditorPage::addVideoFile(const QString& path) {
  if (!document_.isOpen()) return false;
  const QFileInfo source(path);
  if (!source.isFile()) {
    Q_EMIT notice(QStringLiteral("Não encontro o ficheiro «%1».").arg(path));
    return false;
  }
  const QString extension = source.suffix().toLower();
  if (extension == QLatin1String("png") || extension == QLatin1String("tga") || extension == QLatin1String("tif") || extension == QLatin1String("tiff"))
    return addSequence(source);
  try {
    if (smartcg::playsAsIs(std::filesystem::path(path.toStdWString()))) {
      const QString relative = copyIntoScene(QStringLiteral("media"), path, QStringLiteral("video"));
      if (relative.isEmpty()) return false;
      document_.addNode(QStringLiteral("video"), QJsonObject{{"file", relative}});
      return true;
    }
  } catch (const std::exception& e) {
    Q_EMIT notice(QString::fromUtf8(e.what()));
    return false;
  }
  if (importJob_ != 0) {
    Q_EMIT notice(QStringLiteral("Já há um vídeo a converter; espere que acabe."));
    return false;
  }
  startImport(path);
  return true;
}

// Uma sequência de imagens: copiam-se todas as da série para media/<nome>/ e o elemento aponta para a pasta.
bool EditorPage::addSequence(const QFileInfo& first) {
  std::vector<std::filesystem::path> files;
  try {
    files = smartcg::listSequence(std::filesystem::path(first.absoluteFilePath().toStdWString()));
  } catch (const std::exception& e) {
    Q_EMIT notice(QString::fromUtf8(e.what()));
    return false;
  }
  QString base = first.dir().dirName();
  base.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_-]+")), QStringLiteral("-"));
  if (base.isEmpty() || base == QLatin1String("-")) base = QStringLiteral("sequencia");
  const QString root = QDir(workspace_).filePath(QStringLiteral("cenas/%1/media").arg(document_.id()));
  // Uma pasta que já tenha estes mesmos ficheiros serve; senão, a seguinte livre.
  const auto sameFiles = [&](const QDir& folder) {
    for (const auto& file : files) {
      const QFileInfo existing(folder.filePath(QString::fromStdWString(file.filename().wstring())));
      if (!existing.exists() || existing.size() != static_cast<qint64>(std::filesystem::file_size(file))) return false;
    }
    return true;
  };
  QString name;
  for (int n = 1; n < 1000 && name.isEmpty(); n++) {
    const QString candidate = n == 1 ? base : QStringLiteral("%1-%2").arg(base).arg(n);
    const QDir folder(QDir(root).filePath(candidate));
    if (!folder.exists() || sameFiles(folder)) name = candidate;
  }
  if (name.isEmpty()) return false;
  const QDir folder(QDir(root).filePath(name));
  if (!QDir().mkpath(folder.path())) {
    Q_EMIT notice(QStringLiteral("Não consegui criar a pasta da sequência na cena."));
    return false;
  }
  for (const auto& file : files) {
    const QString destination = folder.filePath(QString::fromStdWString(file.filename().wstring()));
    if (QFile::exists(destination)) continue;
    if (!QFile::copy(QString::fromStdWString(file.wstring()), destination)) {
      Q_EMIT notice(QStringLiteral("Não consegui copiar a sequência para a pasta da cena."));
      return false;
    }
  }
  document_.addNode(QStringLiteral("video"), QJsonObject{{"file", QStringLiteral("media/") + name}});
  return true;
}

void EditorPage::startImport(const QString& path) {
  const QString scene = document_.id();
  Q_EMIT notice(QStringLiteral("A converter «%1» para HAP; o elemento junta-se quando acabar.").arg(QFileInfo(path).fileName()));
  importJob_ = -1;  // à espera do número da tarefa
  importScene_ = scene;
  client_->importMedia(scene, path, guarded([this](const QJsonObject& reply) {
    importJob_ = reply.value(QStringLiteral("job")).toInt();
    if (importJob_ > 0) importTimer_.start(700);
    else importJob_ = 0;
  }));
  // Se o motor recusou, não há resposta de sucesso: liberta-se a vez quando o pedido falhar.
  connect(client_, &EngineClient::requestFailed, this, [this] { if (importJob_ == -1) importJob_ = 0; }, Qt::SingleShotConnection);
}

void EditorPage::pollImport() {
  if (importJob_ <= 0) {
    importTimer_.stop();
    return;
  }
  client_->requestMedia(guarded([this](const QJsonObject& reply) {
    for (const auto& entry : reply.value(QStringLiteral("jobs")).toArray()) {
      const QJsonObject job = entry.toObject();
      if (job.value(QStringLiteral("id")).toInt() != importJob_) continue;
      const QString state = job.value(QStringLiteral("state")).toString();
      if (state != QLatin1String("pronto") && state != QLatin1String("falhou")) return;
      importTimer_.stop();
      importJob_ = 0;
      if (state == QLatin1String("falhou")) {
        Q_EMIT notice(job.value(QStringLiteral("message")).toString());
      } else if (document_.isOpen() && document_.id() == importScene_) {
        document_.addNode(QStringLiteral("video"), QJsonObject{{"file", job.value(QStringLiteral("output")).toString()}});
        Q_EMIT notice(QStringLiteral("Vídeo convertido e junto à cena."));
      } else {
        Q_EMIT notice(QStringLiteral("O vídeo foi convertido para a cena «%1», que já não está aberta: junte-o lá.").arg(importScene_));
      }
      return;
    }
  }));
}

void EditorPage::removeSelected() {
  if (!document_.selected().isEmpty()) document_.removeNode(document_.selected());
}

void EditorPage::moveSelected(int delta) {
  const int index = document_.indexOf(document_.selected());
  if (index >= 0) document_.moveNode(document_.selected(), index + delta);
}

void EditorPage::toggleVisible() {
  const QJsonObject node = document_.node(document_.selected());
  if (node.isEmpty()) return;
  setSelectedValue(QStringLiteral("visible"), node.value(QStringLiteral("visible")).toBool(true) ? QJsonValue(false) : QJsonValue());
}

void EditorPage::applyColor(QLineEdit* edit, const QString& key) {
  if (filling_) return;
  QString color = edit->text().trimmed().toUpper();
  if (!color.startsWith(QLatin1Char('#'))) color.prepend(QLatin1Char('#'));
  static const QRegularExpression valid(QStringLiteral("^#[0-9A-F]{6}([0-9A-F]{2})?$"));
  if (valid.match(color).hasMatch()) setSelectedValue(key, color);
  refreshProperties();  // uma cor que não se percebe volta à que estava
}

void EditorPage::pickColor(QLineEdit* edit, const QString& key) {
  const QColor chosen = QColorDialog::getColor(QColor(edit->text().left(7)), this, QStringLiteral("Escolher a cor"));
  if (!chosen.isValid()) return;
  setSelectedValue(key, chosen.name().toUpper());
}

// ---------------------------------------------------------------------------------------------- palco

void EditorPage::sendStage() {
  if (!document_.isOpen() || !client_->connected()) return;
  // O palco mostra a cena como um item novo a traz: cada campo com o texto com que começa.
  QJsonObject fields;
  for (const auto& entry : document_.fields()) fields.insert(entry.toObject().value(QStringLiteral("id")).toString(), entry.toObject().value(QStringLiteral("default")).toString());
  const QJsonObject body{{"command", "show"},
                         {"id", document_.id()},
                         {"scene", document_.scene()},
                         {"fields", fields},
                         {"segment", playSegment_.isEmpty() ? QStringLiteral("hold") : playSegment_},
                         {"t", playTime_}};
  const QString id = document_.id();
  client_->editorShow(
      body,
      guarded([this, id](const QJsonObject& reply) {
        if (document_.id() != id) return;  // a resposta é de uma cena que já não está aberta
        status_->clear();
        applyBoxes(reply);
      }),
      [self = QPointer<EditorPage>(this), id](const QString& reason) {
        if (self && self->document_.id() == id) self->status_->setText(reason);
      });
}

void EditorPage::applyBoxes(const QJsonObject& reply) {
  if (dragging_) return;  // a meio de um arrasto manda o rato; o motor acerta no fim
  boxes_.clear();
  for (const auto& entry : reply.value(QStringLiteral("nodes")).toArray()) {
    const QJsonObject box = entry.toObject();
    const QString id = box.value(QStringLiteral("id")).toString();
    const QJsonObject node = document_.node(id);
    if (node.isEmpty()) continue;
    boxes_.append(StageBox{id, QRectF(box.value(QStringLiteral("x")).toDouble(), box.value(QStringLiteral("y")).toDouble(), box.value(QStringLiteral("width")).toDouble(), box.value(QStringLiteral("height")).toDouble()),
                           node.value(QStringLiteral("visible")).toBool(true), node.value(QStringLiteral("kind")).toString() != QLatin1String("text")});
  }
  stage_->setSceneSize(QSize(reply.value(QStringLiteral("width")).toInt(), reply.value(QStringLiteral("height")).toInt()));
  stage_->setBoxes(boxes_);
}

void EditorPage::play(const QString& segment) {
  if (!document_.isOpen()) return;
  playSegment_ = segment;
  playClock_.start();
  playTimer_.start(40);
  tickPlayback();
}

void EditorPage::tickPlayback() {
  if (playSegment_.isEmpty()) return;
  const double duration = document_.scene().value(QStringLiteral("segments")).toObject().value(playSegment_).toObject().value(QStringLiteral("duration")).toDouble();
  const double elapsed = playClock_.elapsed() / 1000.0;
  // No fim da saída o palco fica um instante vazio, para se ver que saiu, e volta à permanência.
  if (elapsed > duration + (playSegment_ == QLatin1String("out") ? 0.6 : 0.0)) {
    stopPlayback();
    return;
  }
  playTime_ = qMin(elapsed, duration);
  sendStage();
}

void EditorPage::stopPlayback() {
  if (playSegment_.isEmpty()) return;
  playTimer_.stop();
  playSegment_.clear();
  playTime_ = 0;
  sendStage();
}

void EditorPage::refreshStageMessage() {
  if (!client_->connected()) stage_->setMessage(QStringLiteral("À espera do motor"));
  else if (!document_.isOpen()) stage_->setMessage(QStringLiteral("Escolha uma cena em «Cenas», ou crie uma nova."));
  else stage_->setMessage(QString());
}

void EditorPage::refreshMonitor() {
  if (!client_->connected() || !document_.isOpen()) return;
  const QString name = client_->state().value(QStringLiteral("monitors")).toObject().value(QStringLiteral("name")).toString();
  if (name != source_.name()) source_.open(name);
  if (!source_.isOpen()) return;
  QImage image;
  if (source_.read(2, image)) stage_->setImage(image);
}

void EditorPage::showEvent(QShowEvent* event) {
  QWidget::showEvent(event);
  monitorTimer_.start(33);
  if (client_->connected()) client_->requestScenes();
  sendStage();
}

void EditorPage::hideEvent(QHideEvent* event) {
  QWidget::hideEvent(event);
  monitorTimer_.stop();
  playTimer_.stop();
  playSegment_.clear();
  playTime_ = 0;
  if (dragging_) document_.endGroup();
  dragging_ = false;
}
