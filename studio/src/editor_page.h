#pragma once

#include <QCheckBox>
#include <QComboBox>
#include <QFileInfo>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFormLayout>
#include <QFrame>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMap>
#include <QPushButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include <functional>

#include "engine_client.h"
#include "monitor_view.h"
#include "scene_document.h"
#include "stage_view.h"

// Editor: desenhar as cenas. À esquerda as cenas, ao centro o palco, à direita os elementos da cena e os
// painéis de propriedades, animação e campos.
//
// O palco é desenhado pelo motor (o que se vê é o que sai): cada alteração segue como rascunho e o motor
// devolve a caixa de cada elemento, que é com o que se desenha a seleção. O rascunho nunca toca no Programa
// nem na Antevisão; a cena só muda para quem opera quando é gravada.
//
// Teclas: Ctrl+S grava, Ctrl+Z anula, Ctrl+Y refaz; no palco, as setas movem 1 px (10 com Shift) e Delete apaga.
class EditorPage : public QWidget {
  Q_OBJECT
 public:
  explicit EditorPage(EngineClient* client, const QString& workspace, QWidget* parent = nullptr);
  ~EditorPage() override;

  // Como se escolhe a cena nova (um preset, ou em branco, e o nome), se confirma um apagar, se pergunta o que
  // fazer às alterações por gravar e se escolhe uma imagem. Por omissão são caixas de diálogo; os testes
  // trocam-nas. Um nome vazio em NewScene quer dizer que se desistiu.
  enum class Unsaved { Save, Discard, Cancel };
  struct NewScene {
    QString presetId;  // "" = cena em branco
    QString name;
  };
  std::function<NewScene(const QJsonArray& presets)> chooseNewScene;
  std::function<bool(const QString& question)> confirm;
  std::function<Unsaved(const QString& sceneName)> askUnsaved;
  std::function<QString()> askImageFile;
  std::function<QString()> askVideoFile;

  SceneDocument* document() { return &document_; }
  bool hasUnsavedChanges() const { return document_.dirty(); }

  void openScene(const QString& id);            // pergunta primeiro o que fazer às alterações por gravar
  void save(std::function<void()> then = {});   // `then` corre se a cena ficar gravada
  bool addImageFile(const QString& path);       // copia a imagem para a pasta da cena e junta-a como elemento
  // Junta um vídeo: um HAP ou uma imagem de uma sequência (PNG, TGA, TIFF) copia-se para media/ da cena e junta-se já;
  // qualquer outro (ProRes, H.264...) é convertido pelo motor e o elemento junta-se quando a conversão acabar.
  // false se não foi possível começar (o motivo sai em notice).
  bool addVideoFile(const QString& path);
  bool importing() const { return importJob_ != 0; }
  // Antes de fechar o Studio: false se o utilizador quis ficar (ou se gravar falhou).
  bool confirmClose();

 Q_SIGNALS:
  void notice(const QString& message);
  void unsavedChanged(bool unsaved);

 protected:
  void showEvent(QShowEvent* event) override;
  void hideEvent(QHideEvent* event) override;

 private:
  void buildScenes();
  QWidget* buildStage();
  QWidget* buildSide();
  QWidget* buildProperties();
  QWidget* buildAnimation();
  QWidget* buildSceneTab();

  void showScenes(const QJsonArray& scenes);
  void leaveScene(std::function<void()> then);
  void loadScene(const QString& id);
  void newScene();
  void duplicateScene();
  void deleteScene();

  void documentChanged();
  void selectionChanged();
  void refreshLayers();
  void refreshProperties();
  void refreshAnimation();
  void refreshSceneTab();
  void rebuildFieldRows();
  void refreshButtons();
  void refreshStageMessage();
  void refreshMonitor();

  void sendStage();
  void applyBoxes(const QJsonObject& reply);
  void play(const QString& segment);
  void tickPlayback();
  void stopPlayback();

  void addNode(const QString& kind);
  void addImage();
  void addVideo();
  QString copyIntoScene(const QString& folder, const QString& path, const QString& fallbackBase);
  bool addSequence(const QFileInfo& first);
  void startImport(const QString& path);
  void pollImport();
  void removeSelected();
  void moveSelected(int delta);
  void toggleVisible();
  void setSelectedValue(const QString& key, const QJsonValue& value);
  void commitFocusedEdit();
  void selectOpenScene();
  void applyColor(QLineEdit* edit, const QString& key);
  void pickColor(QLineEdit* edit, const QString& key);
  void applyAnimation(const QString& segment);
  QString animationTarget() const { return document_.selected().isEmpty() ? QStringLiteral("*") : document_.selected(); }
  QString sceneName() const;
  QString nodeLabel(const QJsonObject& node) const;

  // Embrulha uma resposta do motor para não correr depois de a página ser destruída.
  EngineClient::Reply guarded(std::function<void(const QJsonObject&)> reply);

  EngineClient* client_;
  QString workspace_;
  SceneDocument document_;
  QJsonArray scenes_;
  bool filling_ = false;  // os painéis estão a ser preenchidos pelo documento, não pelo utilizador

  // Cenas
  QListWidget* sceneList_ = nullptr;
  QFrame* scenesPopup_ = nullptr;
  QPushButton* scenesButton_ = nullptr;
  QPushButton *newButton_ = nullptr, *duplicateSceneButton_ = nullptr, *deleteSceneButton_ = nullptr;

  // Palco
  QLabel* title_ = nullptr;
  StageView* stage_ = nullptr;
  MonitorSource source_;
  QTimer monitorTimer_, playTimer_;
  QElapsedTimer playClock_;
  QString playSegment_;  // "in" ou "out" enquanto a animação passa; vazio em permanência
  double playTime_ = 0;
  bool dragging_ = false;
  QLabel* status_ = nullptr;
  QPushButton *playInButton_ = nullptr, *playOutButton_ = nullptr, *marginsButton_ = nullptr;
  QPushButton *undoButton_ = nullptr, *redoButton_ = nullptr, *saveButton_ = nullptr;
  // O elemento que está a ser arrastado: onde estava ele e a sua caixa quando o arrasto começou.
  QPointF dragNode_, dragBox_;
  QList<StageBox> boxes_;

  // Elementos
  QListWidget* layers_ = nullptr;
  QPushButton *upButton_ = nullptr, *downButton_ = nullptr, *duplicateButton_ = nullptr, *hideButton_ = nullptr, *deleteButton_ = nullptr;
  QList<QPushButton*> tabButtons_;
  QStackedWidget* tabs_ = nullptr;

  // Propriedades
  QLabel* propertiesHint_ = nullptr;
  QWidget* propertiesBody_ = nullptr;
  QFormLayout* propertiesForm_ = nullptr;
  QLineEdit *nameEdit_ = nullptr, *textEdit_ = nullptr, *fillEdit_ = nullptr, *colorEdit_ = nullptr;
  QDoubleSpinBox *xSpin_ = nullptr, *ySpin_ = nullptr, *widthSpin_ = nullptr, *heightSpin_ = nullptr, *radiusSpin_ = nullptr, *fontSizeSpin_ = nullptr, *maxWidthSpin_ = nullptr, *marqueeSpin_ = nullptr;
  QSpinBox* opacitySpin_ = nullptr;
  QComboBox *fieldCombo_ = nullptr, *fontCombo_ = nullptr, *weightCombo_ = nullptr, *alignCombo_ = nullptr;
  QWidget *fillRow_ = nullptr, *colorRow_ = nullptr, *fileRow_ = nullptr;
  QLabel* fileLabel_ = nullptr;
  QCheckBox* loopCheck_ = nullptr;
  QComboBox* endCombo_ = nullptr;
  QDoubleSpinBox* fpsSpin_ = nullptr;
  QTimer importTimer_;
  int importJob_ = 0;       // a conversão de vídeo que se espera (0: nenhuma)
  QString importScene_;     // a cena a que o vídeo convertido se junta

  // Animação
  QLabel* animationTitle_ = nullptr;
  struct AnimationRow {
    QComboBox *preset = nullptr, *ease = nullptr;
    QDoubleSpinBox *duration = nullptr, *delay = nullptr, *distance = nullptr;
  };
  QMap<QString, AnimationRow> animation_;  // "in" e "out"

  // Cena
  QLineEdit* sceneNameEdit_ = nullptr;
  QSpinBox *sceneWidthSpin_ = nullptr, *sceneHeightSpin_ = nullptr, *sceneLayerSpin_ = nullptr;
  QVBoxLayout* fieldsLayout_ = nullptr;
  QString shownFields_;  // os ids dos campos com que as linhas foram montadas
  QMap<QString, QLineEdit*> fieldTitles_, fieldDefaults_;
  QPushButton* addFieldButton_ = nullptr;
};
