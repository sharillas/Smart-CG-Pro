#pragma once

#include <QDialog>
#include <QJsonObject>
#include <QPushButton>
#include <QTreeWidget>

#include <functional>

#include "engine_client.h"

// A lista de projetos e alinhamentos: abrir, criar, mudar o nome, duplicar e apagar.
// Apagar manda para a pasta "lixo" da pasta de trabalho; o que está aberto não se pode apagar.
class ProjectsDialog : public QDialog {
  Q_OBJECT
 public:
  explicit ProjectsDialog(EngineClient* client, QWidget* parent = nullptr);
  ~ProjectsDialog() override;

  // Como se pede um nome e como se confirma um apagar. Por omissão são caixas de diálogo; os testes trocam-nas.
  std::function<QString(const QString& title, const QString& label, const QString& initial)> askName;
  std::function<bool(const QString& question)> confirm;

  void showProjects(const QJsonObject& projects);

 private:
  struct Selection {
    QString project, rundown, name;  // rundown vazio: está escolhido o projeto
    bool valid = false, broken = false;
  };
  Selection selection() const;
  bool isOpen(const Selection& s) const;
  void refreshButtons();
  void run(const QJsonObject& body, EngineClient::Reply onDone = {});
  void openRundown(const QString& project, const QString& rundown);

  void openSelected();
  void newProject();
  void newRundown();
  void renameSelected();
  void duplicateSelected();
  void deleteSelected();

  EngineClient* client_;
  QJsonObject projects_;
  QTreeWidget* tree_;
  QPushButton *open_, *newProject_, *newRundown_, *rename_, *duplicate_, *delete_;
};
