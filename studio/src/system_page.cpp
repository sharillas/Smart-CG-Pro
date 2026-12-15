#include "system_page.h"

#include <smartcg/core/version.h>

#include <QDesktopServices>
#include <QDir>
#include <QGridLayout>
#include <QLocale>
#include <QJsonArray>
#include <QPushButton>
#include <QTimer>
#include <QUrl>

#include "widgets.h"

namespace {

QString key(const char* name) { return QString::fromLatin1(name); }

// "desligado", "à escuta na porta 5702, 12 recebidos" ou o motivo de a porta não ter aberto.
QString describeListener(const QJsonObject& listener, bool withConnections) {
  if (!listener.value(key("enabled")).toBool()) return QStringLiteral("desligado");
  const int port = listener.value(key("port")).toInt();
  if (!listener.value(key("listening")).toBool())
    return QStringLiteral("a porta %1 não abriu: %2").arg(port).arg(listener.value(key("error")).toString());
  QString text = QStringLiteral("à escuta em %1:%2").arg(listener.value(key("bind")).toString()).arg(port);
  if (withConnections) text += QStringLiteral(", %1 ligações").arg(listener.value(key("connections")).toInt());
  text += QStringLiteral(", %1 recebidos").arg(listener.value(key("received")).toInt());
  if (const int rejected = listener.value(key("rejected")).toInt(); rejected > 0) text += QStringLiteral(", %1 recusados").arg(rejected);
  return text;
}

}  // namespace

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

  // As ligações de fora e as fontes de dados. Configuram-se em ligacoes.json e fontes.json, na pasta de trabalho.
  auto* links = ui::panel();
  auto* linksGrid = new QGridLayout(links);
  linksGrid->setContentsMargins(20, 18, 20, 18);
  linksGrid->setHorizontalSpacing(24);
  linksGrid->setVerticalSpacing(10);
  linksGrid->addWidget(ui::label(QStringLiteral("Ligações e fontes de dados"), "title"), 0, 0, 1, 2);
  int linksRow = 1;
  const auto addLink = [&](const QString& name, const char* objectName) {
    linksGrid->addWidget(ui::label(name, "muted"), linksRow, 0);
    QLabel* label = ui::label(QStringLiteral("—"), "value");
    label->setObjectName(QString::fromLatin1(objectName));
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    linksGrid->addWidget(label, linksRow++, 1);
    return label;
  };
  osc_ = addLink(QStringLiteral("OSC"), "linkOsc");
  rosstalk_ = addLink(QStringLiteral("RossTalk"), "linkRosstalk");
  tally_ = addLink(QStringLiteral("Tally (TSL UMD 3.1)"), "linkTally");
  mos_ = addLink(QStringLiteral("MOS (redação)"), "linkMos");
  lastMos_ = addLink(QStringLiteral("Última mensagem MOS"), "linkMosLast");
  data_ = addLink(QStringLiteral("Fontes de dados"), "linkData");
  lastTrigger_ = addLink(QStringLiteral("Último disparo"), "linkLast");
  problems_ = addLink(QStringLiteral("Avisos"), "linkProblems");
  problemsName_ = linksGrid->itemAtPosition(linksRow - 1, 0)->widget();
  problems_->setVisible(false);
  problemsName_->setVisible(false);  // só aparecem quando ligacoes.json, mos.json ou fontes.json têm problemas
  auto* buttons = new QHBoxLayout;
  auto* reloadLinks = new QPushButton(QStringLiteral("Reler ligações"));
  auto* reloadData = new QPushButton(QStringLiteral("Reler fontes"));
  reloadLinks->setObjectName(QStringLiteral("reloadLinks"));
  reloadData->setObjectName(QStringLiteral("reloadData"));
  buttons->addWidget(reloadLinks);
  buttons->addWidget(reloadData);
  auto* reloadMos = new QPushButton(QStringLiteral("Reler MOS"));
  reloadMos->setObjectName(QStringLiteral("reloadMos"));
  buttons->addWidget(reloadMos);
  buttons->addStretch();
  linksGrid->addLayout(buttons, linksRow, 1);
  linksGrid->setColumnStretch(1, 1);
  root->addWidget(links);
  root->addStretch();

  connect(open, &QPushButton::clicked, this, [workspace] { QDesktopServices::openUrl(QUrl::fromLocalFile(workspace)); });
  connect(reloadLinks, &QPushButton::clicked, client, &EngineClient::reloadLinks);
  connect(reloadData, &QPushButton::clicked, client, &EngineClient::reloadData);
  connect(reloadMos, &QPushButton::clicked, client, &EngineClient::reloadMos);
  connect(client, &EngineClient::linksReceived, this, [this](const QJsonObject& value) { showLinks(value); });
  connect(client, &EngineClient::mosReceived, this, [this](const QJsonObject& value) { showMos(value); });
  connect(client, &EngineClient::dataReceived, this, [this](const QJsonObject& value) { showData(value); });
  // Com a página à vista, o estado das ligações atualiza-se de dois em dois segundos.
  auto* refresh = new QTimer(this);
  connect(refresh, &QTimer::timeout, this, [this, client] {
    if (!isVisible() || !client->connected()) return;
    client->requestLinks();
    client->requestData();
    client->requestMos();
  });
  refresh->start(2000);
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

void SystemPage::showLinks(const QJsonObject& links) {
  osc_->setText(describeListener(links.value(key("osc")).toObject(), false));
  rosstalk_->setText(describeListener(links.value(key("rosstalk")).toObject(), true));
  tally_->setText(describeListener(links.value(key("tally")).toObject(), false));
  const QJsonArray events = links.value(key("events")).toArray();
  if (events.isEmpty()) {
    lastTrigger_->setText(QStringLiteral("nenhum ainda"));
  } else {
    const QJsonObject last = events.first().toObject();
    const QString result = last.value(key("result")).toString();
    lastTrigger_->setText(QStringLiteral("%1 %2: %3")
                              .arg(last.value(key("via")).toString().toUpper(), last.value(key("what")).toString(),
                                   result == QLatin1String("ok") ? QStringLiteral("cumprido") : QStringLiteral("falhou (%1)").arg(result)));
  }
  linkProblems_.clear();
  for (const QJsonValue& problem : links.value(key("problems")).toArray()) linkProblems_.append(problem.toString());
  showProblems();
}

// "desligado", ou onde escuta e quanto já recebeu; a última mensagem diz se foi cumprida.
void SystemPage::showMos(const QJsonObject& mos) {
  mosProblems_.clear();
  for (const QJsonValue& problem : mos.value(key("problems")).toArray()) mosProblems_.append(problem.toString());
  showProblems();
  const QJsonObject upper = mos.value(key("upper")).toObject(), lower = mos.value(key("lower")).toObject();
  if (!mos.value(key("enabled")).toBool()) {
    mos_->setText(QStringLiteral("desligado"));
  } else if (!upper.value(key("listening")).toBool()) {
    mos_->setText(QStringLiteral("a porta %1 não abriu: %2").arg(upper.value(key("port")).toInt()).arg(upper.value(key("error")).toString()));
  } else {
    QString text = QStringLiteral("à escuta em %1:%2 (alinhamentos)").arg(mos.value(key("bind")).toString()).arg(upper.value(key("port")).toInt());
    if (lower.value(key("listening")).toBool()) text += QStringLiteral(" e %1 (objetos)").arg(lower.value(key("port")).toInt());
    else text += QStringLiteral("; a porta %1 dos objetos não abriu: %2").arg(lower.value(key("port")).toInt()).arg(lower.value(key("error")).toString());
    text += QStringLiteral(", %1 ligações, %2 mensagens").arg(mos.value(key("connections")).toInt()).arg(mos.value(key("received")).toInt());
    if (const int rejected = mos.value(key("rejected")).toInt(); rejected > 0) text += QStringLiteral(", %1 recusadas").arg(rejected);
    text += QStringLiteral(", %1 alinhamentos").arg(mos.value(key("alignments")).toArray().size());
    mos_->setText(text);
  }
  const QJsonArray events = mos.value(key("events")).toArray();
  if (events.isEmpty()) {
    lastMos_->setText(QStringLiteral("nenhuma ainda"));
  } else {
    const QJsonObject last = events.first().toObject();
    const QString result = last.value(key("result")).toString();
    lastMos_->setText(QStringLiteral("%1: %2").arg(last.value(key("what")).toString(),
                                                   result == QLatin1String("ok") ? QStringLiteral("cumprida") : QStringLiteral("recusada (%1)").arg(result)));
  }
}

void SystemPage::showProblems() {
  const QStringList all = linkProblems_ + mosProblems_ + dataProblems_;
  problems_->setText(all.join(QLatin1Char('\n')));
  problems_->setVisible(!all.isEmpty());
  problemsName_->setVisible(!all.isEmpty());
}

void SystemPage::showData(const QJsonObject& report) {
  dataProblems_.clear();
  for (const QJsonValue& problem : report.value(key("problems")).toArray()) dataProblems_.append(problem.toString());
  showProblems();
  const QJsonArray sources = report.value(key("sources")).toArray();
  if (sources.isEmpty()) {
    data_->setText(QStringLiteral("nenhuma fonte configurada"));
    return;
  }
  int broken = 0;
  QString firstError;
  for (const QJsonValue& value : sources) {
    const QJsonObject source = value.toObject();
    if (source.value(key("state")).toString() != QLatin1String("error")) continue;
    if (++broken == 1) firstError = QStringLiteral("%1: %2").arg(source.value(key("id")).toString(), source.value(key("error")).toString());
  }
  QString text = QStringLiteral("%1 fontes").arg(sources.size());
  if (broken == 0) text += QStringLiteral(", todas a ler bem");
  else text += QStringLiteral(", %1 com erro (%2)").arg(broken).arg(firstError);
  data_->setText(text);
}
