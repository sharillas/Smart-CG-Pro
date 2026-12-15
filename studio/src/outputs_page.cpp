#include "outputs_page.h"

#include <QHBoxLayout>
#include <QHideEvent>
#include <QJsonObject>
#include <QPixmap>
#include <QShowEvent>

#include "widgets.h"

namespace {

QComboBox* makeColorBox() {
  auto* box = new QComboBox;
  box->addItem(QStringLiteral("Rec. 709"), QStringLiteral("rec709"));
  box->addItem(QStringLiteral("Rec. 2020"), QStringLiteral("rec2020"));
  box->addItem(QStringLiteral("HLG (HDR)"), QStringLiteral("hlg"));
  box->addItem(QStringLiteral("PQ (HDR)"), QStringLiteral("pq"));
  box->setToolTip(QStringLiteral("A norma de cor do sinal. O conteúdo é sempre feito em Rec. 709; as outras normas são conversões na saída."));
  return box;
}

QComboBox* makeRangeBox() {
  auto* box = new QComboBox;
  box->addItem(QStringLiteral("Gama completa (0–255)"), QStringLiteral("full"));
  box->addItem(QStringLiteral("Gama legal (16–235)"), QStringLiteral("legal"));
  box->setToolTip(QStringLiteral("Gama legal é o que a maioria dos misturadores e monitores de broadcast espera por SDI."));
  return box;
}

void selectData(QComboBox* box, const QString& data) {
  if (!data.isEmpty()) box->setCurrentIndex(qMax(0, box->findData(data)));
}

// Só vai no pedido o que sai do normal: o motor também só grava isso.
void addColor(QJsonObject& entry, const QComboBox* color, const QComboBox* range) {
  if (color->isEnabled() && color->currentData().toString() != QLatin1String("rec709")) entry.insert(QStringLiteral("color"), color->currentData().toString());
  if (range->isEnabled() && range->currentData().toString() != QLatin1String("full")) entry.insert(QStringLiteral("range"), range->currentData().toString());
}

}  // namespace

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
  auto* refresh = new QPushButton(QStringLiteral("Atualizar ecrãs e placas"));
  header->addWidget(refresh);
  layout->addLayout(header);
  auto* help = ui::label(QStringLiteral("Escolha o sinal de cada ecrã. Fill é a cor e Key é o recorte, para o misturador juntar os dois. "
                                        "Num ecrã que não é o principal a saída ocupa o ecrã inteiro; no principal abre numa janela, "
                                        "para não tapar este programa. Sem placa SDI, o primeiro ecrã da lista marca o ritmo dos frames."),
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

  // Placa SDI
  auto* sdiPanel = ui::panel();
  auto* sdiLayout = new QVBoxLayout(sdiPanel);
  sdiLayout->setContentsMargins(20, 18, 20, 18);
  sdiLayout->setSpacing(12);
  sdiLayout->addWidget(ui::label(QStringLiteral("Placa SDI"), "title"));
  auto* sdiHelp = ui::label(QStringLiteral("Fill e key por SDI com o keyer de uma placa Blackmagic DeckLink: os dois sinais saem do mesmo frame, "
                                           "sempre alinhados. Com uma placa SDI ativa, é ela que marca o ritmo dos frames."),
                            "muted");
  sdiHelp->setWordWrap(true);
  sdiLayout->addWidget(sdiHelp);
  const auto field = [&](QHBoxLayout* row, const QString& caption, QWidget* control, int stretch) {
    auto* column = new QVBoxLayout;
    column->setSpacing(4);
    auto* text = ui::label(caption, "muted");
    text->setBuddy(control);
    control->setAccessibleName(caption);
    column->addWidget(text);
    column->addWidget(control);
    row->addLayout(column, stretch);
  };
  sdiDevice_ = new QComboBox;
  sdiDevice_->setObjectName(QStringLiteral("sdiDevice"));
  sdiFormat_ = new QComboBox;
  sdiFormat_->setObjectName(QStringLiteral("sdiFormat"));
  sdiKeyer_ = new QComboBox;
  sdiKeyer_->setObjectName(QStringLiteral("sdiKeyer"));
  sdiAlpha_ = new QComboBox;
  sdiAlpha_->setObjectName(QStringLiteral("sdiAlpha"));
  sdiAlpha_->addItem(QStringLiteral("Pre-multiplied"), QStringLiteral("premultiplied"));
  sdiAlpha_->addItem(QStringLiteral("Straight"), QStringLiteral("straight"));
  sdiColor_ = makeColorBox();
  sdiColor_->setObjectName(QStringLiteral("sdiColor"));
  sdiRange_ = makeRangeBox();
  sdiRange_->setObjectName(QStringLiteral("sdiRange"));
  sdiQueue_ = new QSpinBox;
  sdiQueue_->setObjectName(QStringLiteral("sdiQueue"));
  sdiQueue_->setRange(2, 6);
  sdiQueue_->setValue(3);
  sdiQueue_->setSuffix(QStringLiteral(" frames"));
  sdiQueue_->setToolTip(QStringLiteral("Frames agendados à frente na placa: menos é resposta mais rápida, mais é folga contra soluços."));
  auto* sdiRow1 = new QHBoxLayout;
  sdiRow1->setSpacing(12);
  field(sdiRow1, QStringLiteral("Placa"), sdiDevice_, 3);
  field(sdiRow1, QStringLiteral("Formato"), sdiFormat_, 2);
  sdiLayout->addLayout(sdiRow1);
  auto* sdiRow2 = new QHBoxLayout;
  sdiRow2->setSpacing(12);
  field(sdiRow2, QStringLiteral("Keyer"), sdiKeyer_, 3);
  field(sdiRow2, QStringLiteral("Alfa"), sdiAlpha_, 1);
  field(sdiRow2, QStringLiteral("Fila"), sdiQueue_, 1);
  sdiLayout->addLayout(sdiRow2);
  auto* sdiRow3 = new QHBoxLayout;
  sdiRow3->setSpacing(12);
  field(sdiRow3, QStringLiteral("Norma de cor"), sdiColor_, 2);
  field(sdiRow3, QStringLiteral("Gama do sinal"), sdiRange_, 2);
  sdiLayout->addLayout(sdiRow3);
  sdiColorNote_ = ui::label(QString(), "muted");
  sdiColorNote_->setObjectName(QStringLiteral("sdiColorNote"));
  sdiColorNote_->setWordWrap(true);
  sdiLayout->addWidget(sdiColorNote_);
  sdiColorNote_->setVisible(false);   // só depois de entrar na secção: antes disso ainda não tem pai
  sdiNotice_ = ui::label(QStringLiteral("À espera do motor para saber que placas há."), "muted");
  sdiNotice_->setObjectName(QStringLiteral("sdiNotice"));
  sdiNotice_->setWordWrap(true);
  sdiLayout->addWidget(sdiNotice_);
  sdiStatus_ = ui::label(QStringLiteral("Sem saída SDI ativa."), "value");
  sdiStatus_->setObjectName(QStringLiteral("sdiStatus"));
  sdiStatus_->setWordWrap(true);
  sdiLayout->addWidget(sdiStatus_);
  root->addWidget(sdiPanel);
  for (QWidget* control : {static_cast<QWidget*>(sdiDevice_), static_cast<QWidget*>(sdiFormat_), static_cast<QWidget*>(sdiKeyer_),
                           static_cast<QWidget*>(sdiAlpha_), static_cast<QWidget*>(sdiQueue_),
                           static_cast<QWidget*>(sdiColor_), static_cast<QWidget*>(sdiRange_)})
    control->setEnabled(false);

  // Osciloscópios do programa
  auto* scopePanel = ui::panel();
  auto* scopeLayout = new QVBoxLayout(scopePanel);
  scopeLayout->setContentsMargins(20, 18, 20, 18);
  scopeLayout->setSpacing(10);
  auto* scopeHeader = new QHBoxLayout;
  scopeHeader->addWidget(ui::label(QStringLiteral("Osciloscópios"), "title"));
  scopeHeader->addStretch();
  scopeMode_ = new QComboBox;
  scopeMode_->setObjectName(QStringLiteral("scopeMode"));
  scopeMode_->setAccessibleName(QStringLiteral("Osciloscópio"));
  scopeMode_->addItem(QStringLiteral("Forma de onda"), QStringLiteral("waveform"));
  scopeMode_->addItem(QStringLiteral("Parada RGB"), QStringLiteral("parade"));
  scopeMode_->addItem(QStringLiteral("Vectorscópio"), QStringLiteral("vector"));
  scopeMode_->addItem(QStringLiteral("Desligado"), QString());
  scopeHeader->addWidget(scopeMode_);
  scopeLayout->addLayout(scopeHeader);
  auto* scopeHelp = ui::label(QStringLiteral("Medem o programa tal como está a sair, sem a norma de cor nem a gama das saídas. Servem para ver se os brancos e os pretos "
                                             "estão onde devem e se a cor está certa."),
                              "muted");
  scopeHelp->setWordWrap(true);
  scopeLayout->addWidget(scopeHelp);
  scopeView_ = new QLabel;
  scopeView_->setObjectName(QStringLiteral("scopeView"));
  scopeView_->setMinimumHeight(120);
  scopeView_->setAlignment(Qt::AlignCenter);
  scopeView_->setAccessibleName(QStringLiteral("Imagem do osciloscópio"));
  scopeLayout->addWidget(scopeView_);
  root->addWidget(scopePanel);

  auto* activePanel = ui::panel();
  auto* activeLayout = new QVBoxLayout(activePanel);
  activeLayout->setContentsMargins(20, 18, 20, 18);
  activeLayout->addWidget(ui::label(QStringLiteral("SAÍDAS ATIVAS"), "section"));
  activeText_ = ui::label(QStringLiteral("À espera do motor."), "value");
  activeText_->setObjectName(QStringLiteral("activeOutputs"));
  activeText_->setWordWrap(true);
  activeLayout->addWidget(activeText_);
  root->addWidget(activePanel);
  root->addStretch();

  scopeTimer_.setInterval(500);
  connect(&scopeTimer_, &QTimer::timeout, this, [this] { refreshScope(); });
  connect(client_, &EngineClient::scopeReceived, this, [this](const QImage& image) {
    if (scopeMode_->currentData().toString().isEmpty()) return;  // chegou depois de o operador o desligar
    scopeView_->setPixmap(QPixmap::fromImage(image));
  });
  connect(scopeMode_, &QComboBox::currentIndexChanged, this, [this] {
    if (scopeMode_->currentData().toString().isEmpty()) {
      scopeView_->clear();
      scopeView_->setText(QStringLiteral("Desligado."));
    } else {
      scopeView_->clear();
      refreshScope();
    }
  });
  connect(refresh, &QPushButton::clicked, client_, &EngineClient::requestDisplays);
  connect(applyButton_, &QPushButton::clicked, this, [this] { apply(); });
  connect(client_, &EngineClient::displaysReceived, this, [this](const QJsonArray& displays) { showDisplays(displays); });
  connect(client_, &EngineClient::stateChanged, this, [this](const QJsonObject& state) { showActive(state); });
  connect(client_, &EngineClient::sdiReceived, this, [this](const QJsonObject& sdi) { showSdi(sdi); });
  connect(client_, &EngineClient::outputsReceived, this, [this](const QJsonArray& outputs) { showApplied(outputs); });
  connect(client_, &EngineClient::outputsApplied, this, [this] {
    touched_.clear();
    sdiTouched_ = false;
    client_->requestOutputs();
    Q_EMIT notice(QStringLiteral("Saídas aplicadas."));
  });
  const auto askEngine = [this] {
    client_->requestDisplays();
    client_->requestSdi();
    client_->requestOutputs();
  };
  connect(refresh, &QPushButton::clicked, this, [this] { client_->requestSdi(); });
  connect(client_, &EngineClient::connectedChanged, this, [this, askEngine](bool connected) {
    applyButton_->setEnabled(connected);
    if (connected) askEngine();
    else activeText_->setText(QStringLiteral("À espera do motor."));
  });

  // A secção SDI: escolher a placa refaz o resto; o que o operador mexe deixa de ser acertado pelo estado.
  connect(sdiDevice_, &QComboBox::currentIndexChanged, this, [this] { sdiDeviceChanged(); });
  connect(sdiKeyer_, &QComboBox::currentIndexChanged, this, [this] { sdiKeyerChanged(); });
  for (QComboBox* box : {sdiDevice_, sdiFormat_, sdiKeyer_, sdiAlpha_, sdiColor_, sdiRange_}) connect(box, &QComboBox::activated, this, [this] { sdiTouched_ = true; });
  connect(sdiColor_, &QComboBox::currentIndexChanged, this, [this] { sdiColorChanged(); });
  connect(sdiQueue_, &QSpinBox::editingFinished, this, [this] { sdiTouched_ = true; });

  applyButton_->setEnabled(client_->connected());
  showDisplays(QJsonArray());
  if (client_->connected()) askEngine();
}

void OutputsPage::showEvent(QShowEvent* event) {
  QWidget::showEvent(event);
  scopeTimer_.start();
  refreshScope();
}

void OutputsPage::hideEvent(QHideEvent* event) {
  QWidget::hideEvent(event);
  scopeTimer_.stop();
}

void OutputsPage::refreshScope() {
  const QString mode = scopeMode_->currentData().toString();
  if (mode.isEmpty() || !client_->connected()) return;
  client_->requestScope(mode, mode == QLatin1String("vector") ? 360 : 640);
}

void OutputsPage::sdiColorChanged() {
  // O motor fala com a placa a 8 bits por canal: o HDR sai, mas com menos degraus do que um sinal HDR a sério tem.
  const QString color = sdiColor_->currentData().toString();
  const bool hdr = color == QLatin1String("pq") || color == QLatin1String("hlg");
  sdiColorNote_->setText(QStringLiteral("HDR por SDI: o Smart CG Pro envia 8 bits por canal e não marca o sinal como HDR. Serve para misturadores e monitores "
                                        "que já estejam ajustados a %1; o gradiente pode mostrar degraus.")
                             .arg(color == QLatin1String("pq") ? QStringLiteral("PQ") : QStringLiteral("HLG")));
  sdiColorNote_->setVisible(hdr);
}

void OutputsPage::rowContentChanged(QComboBox* content, QComboBox* color, QComboBox* range) {
  const QString signal = content->currentData().toString();
  color->setEnabled(signal == QLatin1String("fill") || signal == QLatin1String("fill-straight"));  // o key nunca leva norma de cor
  range->setEnabled(!signal.isEmpty());
}

QJsonObject OutputsPage::sdiDevice() const {
  const int index = sdiDevice_->currentData().toInt();
  for (const auto& entry : sdiDevices_)
    if (entry.toObject().value(QStringLiteral("index")).toInt() == index && index > 0) return entry.toObject();
  return {};
}

void OutputsPage::showSdi(const QJsonObject& sdi) {
  // Guarda o que estava escolhido, para voltar a listar as placas não desfazer a escolha.
  const int device = sdiDevice_->currentData().toInt();
  const QString format = sdiFormat_->currentData().toString(), keyer = sdiKeyer_->currentData().toString(), alpha = sdiAlpha_->currentData().toString();
  const int queue = sdiQueue_->value();
  const QString color = sdiColor_->currentData().toString(), range = sdiRange_->currentData().toString();

  sdiListed_ = true;
  sdiDevices_ = sdi.value(QStringLiteral("devices")).toArray();
  const QString reason = sdi.value(QStringLiteral("reason")).toString();
  if (!sdi.value(QStringLiteral("available")).toBool())
    sdiUnavailable_ = reason == QLatin1String("not-built")
                          ? QStringLiteral("Esta versão não inclui suporte para placas DeckLink.")
                          : QStringLiteral("Para usar uma placa DeckLink, instale o Desktop Video da Blackmagic e reinicie o Smart CG Pro.");
  else if (sdiDevices_.isEmpty()) sdiUnavailable_ = QStringLiteral("Nenhuma placa DeckLink com keyer encontrada.");
  else sdiUnavailable_.clear();

  {
    const QSignalBlocker blocker(sdiDevice_);
    sdiDevice_->clear();
    sdiDevice_->addItem(QStringLiteral("Não usar"), 0);
    for (const auto& entry : sdiDevices_) {
      const QJsonObject card = entry.toObject();
      sdiDevice_->addItem(card.value(QStringLiteral("name")).toString(), card.value(QStringLiteral("index")).toInt());
    }
  }
  sdiDevice_->setEnabled(sdiUnavailable_.isEmpty());
  sdiDeviceChanged();
  if (device > 0 && sdiDevice_->findData(device) > 0) selectSdi(device, format, keyer, alpha, queue, color, range);
  else if (!sdiTouched_ && !appliedSdi_.isEmpty()) showApplied(QJsonArray{appliedSdi_});
}

void OutputsPage::sdiDeviceChanged() {
  const QJsonObject card = sdiDevice();
  const bool chosen = !card.isEmpty();
  const QString format = sdiFormat_->currentData().toString(), keyer = sdiKeyer_->currentData().toString();
  {
    const QSignalBlocker formats(sdiFormat_), keyers(sdiKeyer_);
    sdiFormat_->clear();
    for (const auto& entry : card.value(QStringLiteral("formats")).toArray()) sdiFormat_->addItem(entry.toString(), entry.toString());
    sdiFormat_->setCurrentIndex(qMax(0, sdiFormat_->findData(format)));
    sdiKeyer_->clear();
    const QJsonObject modes = card.value(QStringLiteral("keyer")).toObject();
    if (modes.value(QStringLiteral("external")).toBool()) sdiKeyer_->addItem(QStringLiteral("Externo: fill e key para o misturador"), QStringLiteral("external"));
    if (modes.value(QStringLiteral("internal")).toBool()) sdiKeyer_->addItem(QStringLiteral("Interno: sobre o sinal de entrada"), QStringLiteral("internal"));
    sdiKeyer_->setCurrentIndex(qMax(0, sdiKeyer_->findData(keyer)));
  }
  sdiFormat_->setEnabled(chosen);
  sdiKeyer_->setEnabled(chosen);
  sdiQueue_->setEnabled(chosen);
  sdiColor_->setEnabled(chosen);
  sdiRange_->setEnabled(chosen);
  sdiKeyerChanged();
}

void OutputsPage::sdiKeyerChanged() {
  const QJsonObject card = sdiDevice();
  const bool chosen = !card.isEmpty();
  const bool internal = sdiKeyer_->currentData().toString() == QLatin1String("internal");
  // O keyer interno mistura sempre com a cor já multiplicada pelo alfa.
  if (internal) sdiAlpha_->setCurrentIndex(sdiAlpha_->findData(QStringLiteral("premultiplied")));
  sdiAlpha_->setEnabled(chosen && !internal);

  if (!sdiUnavailable_.isEmpty()) {
    sdiNotice_->setText(sdiUnavailable_);
    return;
  }
  if (!chosen) {
    sdiNotice_->setText(QStringLiteral("Escolha a placa para ligar a saída SDI."));
    return;
  }
  const QString model = card.value(QStringLiteral("model")).toString();
  const bool pairs = model.contains(QLatin1String("Duo 2")) || model.contains(QLatin1String("Quad 2"));
  QString cables;
  if (internal)
    cables = pairs ? QStringLiteral("Cabos: o sinal entra no primeiro conector do par e sai, já com o grafismo, no segundo (Duo 2: entra no SDI 1, sai no SDI 2).")
                   : QStringLiteral("Cabos: o sinal entra num conector da saída e sai, já com o grafismo, no outro; veja o manual da placa.");
  else
    cables = pairs ? QStringLiteral("Cabos: key no primeiro conector do par, fill no segundo (Duo 2: SDI 1 = key, SDI 2 = fill).")
                   : QStringLiteral("Cabos: um conector da saída leva o fill e o outro o key; veja o manual da placa.");
  if (!card.value(QStringLiteral("reference")).toBool()) cables += QStringLiteral(" Esta placa não tem entrada de referência.");
  sdiNotice_->setText(cables);
}

void OutputsPage::selectSdi(int device, const QString& format, const QString& keyer, const QString& alpha, int queue, const QString& color, const QString& range) {
  sdiDevice_->setCurrentIndex(qMax(0, sdiDevice_->findData(device)));
  if (sdiDevice().isEmpty()) return;
  if (!format.isEmpty()) sdiFormat_->setCurrentIndex(qMax(0, sdiFormat_->findData(format)));
  if (!keyer.isEmpty()) sdiKeyer_->setCurrentIndex(qMax(0, sdiKeyer_->findData(keyer)));
  if (!alpha.isEmpty() && sdiAlpha_->isEnabled()) sdiAlpha_->setCurrentIndex(qMax(0, sdiAlpha_->findData(alpha)));
  if (queue >= sdiQueue_->minimum() && queue <= sdiQueue_->maximum()) sdiQueue_->setValue(queue);
  selectData(sdiColor_, color);
  selectData(sdiRange_, range);
}

void OutputsPage::showApplied(const QJsonArray& outputs) {
  appliedSdi_ = QJsonObject();
  for (const auto& entry : outputs)
    if (entry.toObject().contains(QStringLiteral("sdi"))) appliedSdi_ = entry.toObject();
  if (sdiTouched_ || appliedSdi_.isEmpty()) return;
  // A placa procura-se pelo identificador, que não muda se o controlador as reordenar; senão pelo número.
  int device = appliedSdi_.value(QStringLiteral("sdi")).toInt();
  const qint64 id = appliedSdi_.value(QStringLiteral("id")).toInteger();
  for (const auto& entry : sdiDevices_)
    if (id != 0 && entry.toObject().value(QStringLiteral("id")).toInteger() == id) device = entry.toObject().value(QStringLiteral("index")).toInt();
  selectSdi(device, appliedSdi_.value(QStringLiteral("format")).toString(), appliedSdi_.value(QStringLiteral("keyer")).toString(),
            appliedSdi_.value(QStringLiteral("alpha")).toString(), appliedSdi_.value(QStringLiteral("queue")).toInt(),
            appliedSdi_.value(QStringLiteral("color")).toString(QStringLiteral("rec709")), appliedSdi_.value(QStringLiteral("range")).toString(QStringLiteral("full")));
}

void OutputsPage::showDisplays(const QJsonArray& displays) {
  // Cada ecrã mostra o que está mesmo ativo no motor, a não ser que o operador já lhe tenha mexido:
  // assim, "Aplicar saídas" nunca fecha por engano uma saída que está no ar.
  QMap<int, Choice> chosen = active_;
  for (const Row& row : rows_)
    if (touched_.contains(row.display))
      chosen.insert(row.display, {row.content->currentData().toString(), row.color->currentData().toString(), row.range->currentData().toString()});
  rows_.clear();
  ui::clearLayout(displaysLayout_);

  if (displays.isEmpty()) {
    displaysLayout_->addWidget(ui::label(QStringLiteral("Ainda não sei que ecrãs há. Carregue em \"Atualizar ecrãs e placas\" quando o motor estiver ligado."), "muted"));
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
    const Choice choice = chosen.value(index);
    content->setCurrentIndex(qMax(0, content->findData(choice.content)));
    content->setAccessibleName(QStringLiteral("Sinal do ecrã %1").arg(index));
    caption->setBuddy(content);
    auto* color = makeColorBox();
    color->setAccessibleName(QStringLiteral("Norma de cor do ecrã %1").arg(index));
    selectData(color, choice.color);
    auto* range = makeRangeBox();
    range->setAccessibleName(QStringLiteral("Gama do ecrã %1").arg(index));
    selectData(range, choice.range);
    rowContentChanged(content, color, range);
    connect(content, &QComboBox::currentIndexChanged, this, [this, content, color, range] { rowContentChanged(content, color, range); });
    for (QComboBox* box : {content, color, range}) connect(box, &QComboBox::activated, this, [this, index] { touched_.insert(index); });
    rowLayout->addWidget(content);
    rowLayout->addWidget(color);
    rowLayout->addWidget(range);
    displaysLayout_->addWidget(row);
    rows_.append({index, content, color, range});
  }
}

void OutputsPage::showActive(const QJsonObject& state) {
  QStringList lines;
  active_.clear();
  QJsonObject sdi;
  for (const auto& entry : state.value(QStringLiteral("outputs")).toArray()) {
    const QJsonObject output = entry.toObject();
    const bool lost = output.value(QStringLiteral("status")).toString() != QLatin1String("ok");
    const int display = output.value(QStringLiteral("display")).toInt();
    if (display > 0 && !lost)
      active_.insert(display, {output.value(QStringLiteral("content")).toString(), output.value(QStringLiteral("color")).toString(QStringLiteral("rec709")),
                               output.value(QStringLiteral("range")).toString(QStringLiteral("full"))});
    if (output.value(QStringLiteral("kind")).toString() == QLatin1String("sdi")) sdi = output;
    lines << QStringLiteral("%1 · %2%3").arg(output.value(QStringLiteral("name")).toString(), output.value(QStringLiteral("content")).toString(),
                                              lost ? QStringLiteral(" · PERDIDA: volte a aplicar as saídas") : QString());
  }
  // Saídas pedidas que não abriram (por exemplo no arranque do motor): o operador tem de saber, e porquê.
  QString sdiProblem;
  for (const auto& entry : state.value(QStringLiteral("outputProblems")).toArray()) {
    const QString problem = entry.toString();
    lines << QStringLiteral("NÃO ABRIU: %1").arg(problem);
    if (sdiProblem.isEmpty() && problem.contains(QLatin1String("SDI"), Qt::CaseInsensitive)) sdiProblem = problem;
  }
  activeText_->setText(lines.isEmpty() ? QStringLiteral("Nenhuma.") : lines.join(QStringLiteral("\n")));
  for (const Row& row : rows_) {
    if (touched_.contains(row.display)) continue;
    const Choice choice = active_.value(row.display);
    row.content->setCurrentIndex(qMax(0, row.content->findData(choice.content)));
    selectData(row.color, choice.color);
    selectData(row.range, choice.range);
  }

  // Placa SDI: a referência e os contadores, e a secção a acompanhar o que está mesmo ativo.
  const bool sdiLost = !sdi.isEmpty() && sdi.value(QStringLiteral("status")).toString() != QLatin1String("ok");
  if (sdi.isEmpty() && !appliedSdi_.isEmpty()) {
    // Está pedida mas não está no ar: não abriu. Fica escolhida, para "Aplicar saídas" tentar outra vez.
    sdiStatus_->setText(QStringLiteral("A saída SDI pedida não está ativa%1. Carregue em \"Aplicar saídas\" para tentar outra vez.")
                            .arg(sdiProblem.isEmpty() ? QString() : QStringLiteral(": ") + sdiProblem));
  } else if (sdi.isEmpty()) {
    sdiStatus_->setText(QStringLiteral("Sem saída SDI ativa."));
  } else if (sdiLost) {
    sdiStatus_->setText(QStringLiteral("Saída SDI PERDIDA: veja a placa e os cabos, e volte a aplicar as saídas."));
  } else {
    const QString reference = sdi.value(QStringLiteral("reference")).toString();
    QString text = reference == QLatin1String("locked")     ? QStringLiteral("Referência: presa · ")
                   : reference == QLatin1String("unlocked") ? QStringLiteral("Referência: livre · ")
                                                            : QString();
    text += QStringLiteral("Atrasados: %1 · Perdidos: %2").arg(sdi.value(QStringLiteral("late")).toInteger()).arg(sdi.value(QStringLiteral("dropped")).toInteger());
    sdiStatus_->setText(text);
  }
  if (sdiTouched_) return;
  if (sdi.isEmpty()) {
    if (appliedSdi_.isEmpty()) sdiDevice_->setCurrentIndex(0);
  } else if (!sdiLost) {
    // O estado diz a placa, o formato e o alfa; o keyer e a fila só as saídas pedidas os sabem.
    const QString alpha = sdi.value(QStringLiteral("content")).toString() == QLatin1String("fill+key-straight") ? QStringLiteral("straight")
                                                                                                             : QStringLiteral("premultiplied");
    selectSdi(sdi.value(QStringLiteral("device")).toInt(), sdi.value(QStringLiteral("format")).toString(), QString(), alpha, 0,
              sdi.value(QStringLiteral("color")).toString(QStringLiteral("rec709")), sdi.value(QStringLiteral("range")).toString(QStringLiteral("full")));
  }
}

QJsonArray OutputsPage::selectedOutputs() const {
  QJsonArray outputs;
  for (const Row& row : rows_) {
    const QString content = row.content->currentData().toString();
    if (content.isEmpty()) continue;
    QJsonObject entry{{"display", row.display}, {"content", content}};
    addColor(entry, row.color, row.range);
    outputs.append(entry);
  }
  const QJsonObject card = sdiDevice();
  if (card.isEmpty() && !sdiListed_ && !sdiTouched_ && !appliedSdi_.isEmpty()) {
    // Ainda não se sabe que placas há (a lista não chegou): a saída SDI pedida segue tal como está, para
    // aplicar outra coisa não a tirar do ar.
    outputs.append(appliedSdi_);
    return outputs;
  }
  if (!card.isEmpty() && sdiFormat_->count() > 0) {
    const QString keyer = sdiKeyer_->currentData().toString();
    QJsonObject entry{{"sdi", card.value(QStringLiteral("index")).toInt()},
                      {"id", card.value(QStringLiteral("id")).toInteger()},
                      {"format", sdiFormat_->currentData().toString()},
                      {"keyer", keyer},
                      {"alpha", keyer == QLatin1String("internal") ? QStringLiteral("premultiplied") : sdiAlpha_->currentData().toString()},
                      {"queue", sdiQueue_->value()}};
    addColor(entry, sdiColor_, sdiRange_);
    outputs.append(entry);
  }
  return outputs;
}

void OutputsPage::apply() { client_->setOutputs(selectedOutputs()); }
