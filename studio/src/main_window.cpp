#include "main_window.h"

#include <QCloseEvent>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QMessageBox>
#include <QPixmap>
#include <QPushButton>

#include "editor_page.h"
#include "operate_page.h"
#include "outputs_page.h"
#include "projects_dialog.h"
#include "system_page.h"
#include "widgets.h"

MainWindow::MainWindow(EngineClient* client, const QString& workspace, QWidget* parent) : QWidget(parent), client_(client) {
  setWindowTitle(QStringLiteral("Smart CG Pro"));
  setMinimumSize(1180, 700);
  resize(1400, 860);

  auto* root = new QHBoxLayout(this);
  root->setContentsMargins(0, 0, 0, 0);
  root->setSpacing(0);

  // Barra lateral
  auto* sidebar = new QWidget;
  sidebar->setObjectName(QStringLiteral("sidebar"));
  sidebar->setAttribute(Qt::WA_StyledBackground);
  sidebar->setFixedWidth(200);
  auto* side = new QVBoxLayout(sidebar);
  side->setContentsMargins(14, 18, 14, 14);
  side->setSpacing(6);
  auto* brand = new QHBoxLayout;
  auto* logo = new QLabel;
  logo->setPixmap(QPixmap(QStringLiteral(":/logo.png")).scaled(36, 36, Qt::KeepAspectRatio, Qt::SmoothTransformation));
  brand->addWidget(logo);
  brand->addWidget(ui::label(QStringLiteral("Smart CG Pro"), "brand"), 1);
  side->addLayout(brand);
  side->addSpacing(18);

  pages_ = new QStackedWidget;
  const auto addPage = [&](const QString& title, QWidget* page) {
    auto* button = new QPushButton(title);
    button->setProperty("nav", true);
    side->addWidget(button);
    navigation_.append(button);
    const int index = pages_->addWidget(page);
    connect(button, &QPushButton::clicked, this, [this, index] { showPageAt(index); });
  };
  auto* outputs = new OutputsPage(client_);
  auto* operate = new OperatePage(client_, workspace);
  connect(operate, &OperatePage::projectsRequested, this, [this] {
    ProjectsDialog dialog(client_, this);
    dialog.exec();
  });
  editor_ = new EditorPage(client_, workspace);
  addPage(QStringLiteral("Operar"), operate);
  addPage(QStringLiteral("Editor"), editor_);
  editorButton_ = navigation_.last();
  // O que se desenhou e ainda não se gravou fica à espera na página: o botão diz que há lá trabalho por gravar.
  connect(editor_, &EditorPage::unsavedChanged, this, [this](bool unsaved) { editorButton_->setText(unsaved ? QStringLiteral("Editor  •") : QStringLiteral("Editor")); });
  connect(editor_, &EditorPage::notice, this, [this](const QString& message) { showNotice(message); });
  addPage(QStringLiteral("Saídas"), outputs);
  addPage(QStringLiteral("Sistema"), new SystemPage(client_, workspace));
  showPageAt(0);
  side->addStretch();

  auto* engineRow = new QHBoxLayout;
  engineDot_ = new QLabel(QStringLiteral("●"));
  engineText_ = ui::label(QString(), "muted");
  engineText_->setWordWrap(true);
  engineRow->addWidget(engineDot_);
  engineRow->addWidget(engineText_, 1);
  side->addLayout(engineRow);
  root->addWidget(sidebar);

  // Páginas, com a barra de avisos por baixo
  auto* right = new QVBoxLayout;
  right->setContentsMargins(0, 0, 0, 0);
  right->setSpacing(0);
  right->addWidget(pages_, 1);
  noticeBar_ = new QWidget;
  noticeBar_->setObjectName(QStringLiteral("noticeBar"));
  noticeBar_->setAttribute(Qt::WA_StyledBackground);
  auto* noticeLayout = new QHBoxLayout(noticeBar_);
  noticeLayout->setContentsMargins(20, 10, 12, 10);
  notice_ = new QLabel;
  notice_->setWordWrap(true);
  noticeLayout->addWidget(notice_, 1);
  auto* dismiss = new QPushButton(QStringLiteral("Fechar aviso"));
  noticeLayout->addWidget(dismiss);
  noticeBar_->hide();
  right->addWidget(noticeBar_);
  root->addLayout(right, 1);

  noticeTimer_.setSingleShot(true);
  connect(&noticeTimer_, &QTimer::timeout, noticeBar_, &QWidget::hide);
  connect(dismiss, &QPushButton::clicked, noticeBar_, &QWidget::hide);
  connect(outputs, &OutputsPage::notice, this, [this](const QString& message) { showNotice(message); });
  connect(client_, &EngineClient::requestFailed, this, [this](const QString& message) { showNotice(message); });
  connect(client_, &EngineClient::connectedChanged, this, [this] { showEngine(); });
  connect(client_, &EngineClient::stateChanged, this, [this] { showEngine(); });
  showEngine();
}

void MainWindow::showEngine() {
  const bool connected = client_->connected();
  engineDot_->setStyleSheet(QStringLiteral("color: %1;").arg(connected ? QStringLiteral("#5BC87A") : QStringLiteral("#C9C3BB")));
  if (!connected) {
    engineText_->setText(QStringLiteral("Motor desligado"));
    return;
  }
  const double fps = client_->state().value(QStringLiteral("fps")).toDouble();
  engineText_->setText(fps > 0 ? QStringLiteral("Motor ligado · %1 fps").arg(fps, 0, 'f', 0) : QStringLiteral("Motor ligado"));
}

void MainWindow::showPage(const QString& name) {
  const int index = name == QLatin1String("editor") ? 1 : name == QLatin1String("saidas") ? 2 : name == QLatin1String("sistema") ? 3 : 0;
  showPageAt(index);
}

void MainWindow::showPageAt(int index) {
  pages_->setCurrentIndex(index);
  // A página atual marca-se com uma propriedade, que a folha de estilos pinta.
  for (int i = 0; i < navigation_.size(); i++) {
    navigation_[i]->setProperty("current", i == index);
    ui::restyle(navigation_[i]);
  }
}

void MainWindow::showNotice(const QString& message) {
  notice_->setText(message);
  noticeBar_->show();
  noticeTimer_.start(8000);
}

void MainWindow::closeEvent(QCloseEvent* event) {
  // Uma cena com alterações por gravar: gravar, deitar fora ou ficar.
  if (shutdownOnClose_ && !editor_->confirmClose()) {
    showPageAt(1);
    event->ignore();
    return;
  }
  if (!shutdownOnClose_ || !client_->connected()) {
    event->accept();
    return;
  }
  // Fechar o Studio fecha o motor: se houver grafismos no ar, saem. Confirma antes.
  const qsizetype onAir = client_->state().value(QStringLiteral("layers")).toArray().size();
  if (onAir > 0) {
    QMessageBox box(this);
    box.setIcon(QMessageBox::Warning);
    box.setWindowTitle(QStringLiteral("Smart CG Pro"));
    box.setText(onAir == 1 ? QStringLiteral("Há 1 grafismo no ar.") : QStringLiteral("Há %1 grafismos no ar.").arg(onAir));
    box.setInformativeText(QStringLiteral("Fechar o Smart CG Pro tira-os do ar e fecha as saídas."));
    QPushButton* close = box.addButton(QStringLiteral("Fechar e tirar do ar"), QMessageBox::DestructiveRole);
    box.setDefaultButton(box.addButton(QStringLiteral("Continuar a emitir"), QMessageBox::RejectRole));
    box.exec();
    if (box.clickedButton() != close) {
      event->ignore();
      return;
    }
  }
  client_->shutdown();
  QElapsedTimer wait;
  wait.start();
  while (client_->connected() && wait.elapsed() < 1500) QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
  event->accept();
}
