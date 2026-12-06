#include "projects_dialog.h"

#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QMessageBox>
#include <QVBoxLayout>

#include "widgets.h"

namespace {
constexpr int kProjectRole = Qt::UserRole, kRundownRole = Qt::UserRole + 1, kNameRole = Qt::UserRole + 2, kBrokenRole = Qt::UserRole + 3;
}

ProjectsDialog::ProjectsDialog(EngineClient* client, QWidget* parent) : QDialog(parent), client_(client) {
  setWindowTitle(QStringLiteral("Projetos e alinhamentos"));
  resize(560, 440);
  askName = [this](const QString& title, const QString& label, const QString& initial) {
    bool ok = false;
    const QString name = QInputDialog::getText(this, title, label, QLineEdit::Normal, initial, &ok);
    return ok ? name.trimmed() : QString();
  };
  confirm = [this](const QString& question) {
    QMessageBox box(QMessageBox::Question, QStringLiteral("Apagar"), question, QMessageBox::NoButton, this);
    QPushButton* yes = box.addButton(QStringLiteral("Apagar"), QMessageBox::DestructiveRole);
    box.setDefaultButton(box.addButton(QStringLiteral("Manter"), QMessageBox::RejectRole));
    box.exec();
    return box.clickedButton() == yes;
  };

  auto* root = new QVBoxLayout(this);
  root->setContentsMargins(16, 16, 16, 16);
  root->setSpacing(10);
  auto* intro = ui::label(QStringLiteral("Um projeto é um evento. Cada projeto tem um ou mais alinhamentos, por exemplo um por dia."), "muted");
  intro->setWordWrap(true);
  root->addWidget(intro);

  auto* body = new QHBoxLayout;
  tree_ = new QTreeWidget;
  tree_->setObjectName(QStringLiteral("projectsTree"));
  tree_->setHeaderHidden(true);
  tree_->setRootIsDecorated(true);
  body->addWidget(tree_, 1);

  auto* buttons = new QVBoxLayout;
  const auto add = [&](const QString& text, const char* name, const QString& tip) {
    auto* b = new QPushButton(text);
    b->setObjectName(QString::fromLatin1(name));
    b->setToolTip(tip);
    buttons->addWidget(b);
    return b;
  };
  open_ = add(QStringLiteral("Abrir"), "openButton", QStringLiteral("Passa a operar o alinhamento escolhido. O que está no ar não sai"));
  open_->setProperty("accent", true);
  buttons->addSpacing(8);
  newProject_ = add(QStringLiteral("Novo projeto…"), "newProjectButton", QStringLiteral("Cria um projeto com um alinhamento vazio e abre-o"));
  newRundown_ = add(QStringLiteral("Novo alinhamento…"), "newRundownButton", QStringLiteral("Cria um alinhamento vazio no projeto escolhido e abre-o"));
  rename_ = add(QStringLiteral("Mudar o nome…"), "renameButton", QStringLiteral("Muda o nome do que está escolhido"));
  duplicate_ = add(QStringLiteral("Duplicar"), "duplicateButton", QStringLiteral("Faz uma cópia do alinhamento escolhido, com os mesmos itens"));
  delete_ = add(QStringLiteral("Apagar…"), "deleteButton", QStringLiteral("Move para a pasta \"lixo\" da pasta de trabalho. O que está aberto não se pode apagar"));
  buttons->addStretch();
  auto* close = add(QStringLiteral("Fechar"), "closeButton", QString());
  body->addLayout(buttons);
  root->addLayout(body, 1);

  connect(open_, &QPushButton::clicked, this, [this] { openSelected(); });
  connect(newProject_, &QPushButton::clicked, this, [this] { newProject(); });
  connect(newRundown_, &QPushButton::clicked, this, [this] { newRundown(); });
  connect(rename_, &QPushButton::clicked, this, [this] { renameSelected(); });
  connect(duplicate_, &QPushButton::clicked, this, [this] { duplicateSelected(); });
  connect(delete_, &QPushButton::clicked, this, [this] { deleteSelected(); });
  connect(close, &QPushButton::clicked, this, &QDialog::reject);
  connect(tree_, &QTreeWidget::itemSelectionChanged, this, [this] { refreshButtons(); });
  connect(tree_, &QTreeWidget::itemDoubleClicked, this, [this] {
    if (open_->isEnabled()) openSelected();
  });
  connect(client_, &EngineClient::projectsReceived, this, [this](const QJsonObject& projects) { showProjects(projects); });

  refreshButtons();
  client_->requestProjects();
}

// A árvore e os botões são destruídos depois do que é desta janela: a partir daqui não avisam mais nada.
ProjectsDialog::~ProjectsDialog() {
  const QList<QWidget*> children = findChildren<QWidget*>();
  for (QWidget* child : children) child->disconnect(this);
}

void ProjectsDialog::showProjects(const QJsonObject& projects) {
  const Selection before = selection();
  projects_ = projects;
  const QJsonObject open = projects.value(QStringLiteral("open")).toObject();
  tree_->clear();
  QTreeWidgetItem* toSelect = nullptr;
  for (const auto& entry : projects.value(QStringLiteral("projects")).toArray()) {
    const QJsonObject project = entry.toObject();
    const QString projectId = project.value(QStringLiteral("id")).toString();
    auto* top = new QTreeWidgetItem(tree_, {project.value(QStringLiteral("name")).toString()});
    top->setData(0, kProjectRole, projectId);
    top->setData(0, kNameRole, project.value(QStringLiteral("name")).toString());
    for (const auto& child : project.value(QStringLiteral("rundowns")).toArray()) {
      const QJsonObject rundown = child.toObject();
      const QString rundownId = rundown.value(QStringLiteral("id")).toString();
      const QString error = rundown.value(QStringLiteral("error")).toString();
      const int count = rundown.value(QStringLiteral("items")).toInt();
      const bool isOpenOne = projectId == open.value(QStringLiteral("project")).toString() && rundownId == open.value(QStringLiteral("rundown")).toString();
      QString text = rundown.value(QStringLiteral("name")).toString();
      if (!error.isEmpty()) text += QStringLiteral(" · não se consegue ler");
      else text += count == 1 ? QStringLiteral(" · 1 item") : QStringLiteral(" · %1 itens").arg(count);
      if (isOpenOne) text += QStringLiteral(" · aberto");
      auto* item = new QTreeWidgetItem(top, {text});
      item->setData(0, kProjectRole, projectId);
      item->setData(0, kRundownRole, rundownId);
      item->setData(0, kNameRole, rundown.value(QStringLiteral("name")).toString());
      item->setData(0, kBrokenRole, !error.isEmpty());
      if (!error.isEmpty()) item->setToolTip(0, error);
      if (isOpenOne) {
        QFont bold = item->font(0);
        bold.setBold(true);
        item->setFont(0, bold);
      }
      // Fica escolhido o que estava; à primeira, o que está aberto.
      if (before.valid ? (before.project == projectId && before.rundown == rundownId) : isOpenOne) toSelect = item;
    }
    if (before.valid && before.rundown.isEmpty() && before.project == projectId) toSelect = top;
    top->setExpanded(true);
  }
  if (toSelect) tree_->setCurrentItem(toSelect);
  refreshButtons();
}

ProjectsDialog::Selection ProjectsDialog::selection() const {
  const QTreeWidgetItem* item = tree_->currentItem();
  if (!item) return {};
  return {item->data(0, kProjectRole).toString(), item->data(0, kRundownRole).toString(), item->data(0, kNameRole).toString(), true,
          item->data(0, kBrokenRole).toBool()};
}

// O alinhamento aberto, ou o projeto que o tem.
bool ProjectsDialog::isOpen(const Selection& s) const {
  const QJsonObject open = projects_.value(QStringLiteral("open")).toObject();
  if (s.project != open.value(QStringLiteral("project")).toString()) return false;
  return s.rundown.isEmpty() || s.rundown == open.value(QStringLiteral("rundown")).toString();
}

void ProjectsDialog::refreshButtons() {
  const Selection s = selection();
  const bool rundown = s.valid && !s.rundown.isEmpty();
  open_->setEnabled(rundown && !s.broken && !isOpen(s));
  newRundown_->setEnabled(s.valid);
  rename_->setEnabled(s.valid && !s.broken);
  duplicate_->setEnabled(rundown && !s.broken);
  delete_->setEnabled(s.valid && !isOpen(s));
}

void ProjectsDialog::run(const QJsonObject& body, EngineClient::Reply onDone) {
  client_->projectsCommand(body, [this, onDone = std::move(onDone)](const QJsonObject& reply) {
    if (onDone) onDone(reply);
    client_->requestProjects();
  });
}

void ProjectsDialog::openRundown(const QString& project, const QString& rundown) {
  client_->projectsCommand({{"command", "open"}, {"project", project}, {"rundown", rundown}}, [this](const QJsonObject&) { accept(); });
}

void ProjectsDialog::openSelected() {
  const Selection s = selection();
  if (s.valid && !s.rundown.isEmpty()) openRundown(s.project, s.rundown);
}

void ProjectsDialog::newProject() {
  const QString name = askName(QStringLiteral("Novo projeto"), QStringLiteral("Nome do projeto (o evento):"), QString());
  if (name.isEmpty()) return;
  run({{"command", "create"}, {"name", name}},
      [this](const QJsonObject& reply) { openRundown(reply.value(QStringLiteral("project")).toString(), reply.value(QStringLiteral("rundown")).toString()); });
}

void ProjectsDialog::newRundown() {
  const Selection s = selection();
  if (!s.valid) return;
  const QString name = askName(QStringLiteral("Novo alinhamento"), QStringLiteral("Nome do alinhamento (por exemplo, o dia):"), QString());
  if (name.isEmpty()) return;
  run({{"command", "create-rundown"}, {"project", s.project}, {"name", name}},
      [this](const QJsonObject& reply) { openRundown(reply.value(QStringLiteral("project")).toString(), reply.value(QStringLiteral("rundown")).toString()); });
}

void ProjectsDialog::renameSelected() {
  const Selection s = selection();
  if (!s.valid) return;
  const QString name = askName(QStringLiteral("Mudar o nome"), QStringLiteral("Nome novo:"), s.name);
  if (name.isEmpty() || name == s.name) return;
  if (s.rundown.isEmpty()) run({{"command", "rename"}, {"project", s.project}, {"name", name}});
  else run({{"command", "rename-rundown"}, {"project", s.project}, {"rundown", s.rundown}, {"name", name}});
}

void ProjectsDialog::duplicateSelected() {
  const Selection s = selection();
  if (s.valid && !s.rundown.isEmpty()) run({{"command", "duplicate-rundown"}, {"project", s.project}, {"rundown", s.rundown}});
}

void ProjectsDialog::deleteSelected() {
  const Selection s = selection();
  if (!s.valid || isOpen(s)) return;
  const QString what = s.rundown.isEmpty() ? QStringLiteral("o projeto «%1», com todos os seus alinhamentos").arg(s.name) : QStringLiteral("o alinhamento «%1»").arg(s.name);
  if (!confirm(QStringLiteral("Apagar %1?\n\nNada é destruído: vai para a pasta \"lixo\", dentro da pasta de trabalho.").arg(what))) return;
  if (s.rundown.isEmpty()) run({{"command", "delete"}, {"project", s.project}});
  else run({{"command", "delete-rundown"}, {"project", s.project}, {"rundown", s.rundown}});
}
