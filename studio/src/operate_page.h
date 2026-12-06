#pragma once

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QPushButton>
#include <QSet>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include "engine_client.h"
#include "monitor_view.h"
#include "rundown_model.h"

// Operar: a janela do design 3. Antevisão e Programa lado a lado, o alinhamento, o item escolhido e o que
// está no ar. O alinhamento vive no motor: aqui mostra-se o que ele envia e pedem-se as alterações.
//
// Teclas (com esta página à vista): Espaço põe no ar o item da antevisão; Shift+Espaço tira o último que
// entrou; F1 a F12 põem ou tiram o item com essa tecla; Esc limpa tudo. Dentro de um campo de texto o Espaço
// escreve um espaço e o Esc só sai do campo.
class OperatePage : public QWidget {
  Q_OBJECT
 public:
  explicit OperatePage(EngineClient* client, const QString& workspace, QWidget* parent = nullptr);
  ~OperatePage() override;

  void addItem(const QString& sceneId);  // um item novo desta cena, a seguir ao da antevisão
  void flushEdits();                     // envia já o que foi escrito nos campos e ainda não seguiu

 Q_SIGNALS:
  void projectsRequested();  // o operador quer ver a lista de projetos e alinhamentos

 private:
  void buildTopBar(QVBoxLayout* root);
  void buildMonitors(QVBoxLayout* root);
  void buildBottom(QVBoxLayout* root);
  QWidget* monitorColumn(const QString& title, const QString& key, MonitorView*& view);

  void showRundown(const QJsonObject& rundown);
  void showState(const QJsonObject& state);
  void showScenes(const QJsonArray& scenes);
  void syncSelection();
  void rebuildItemPanel();
  void refreshItemPanel();
  void refreshOnAir();
  void refreshCountdowns();
  void refreshButtons();
  void refreshMonitors();
  void refreshPreviewMessage();

  void take();
  void out();
  void escape();
  void toggleKey(int number);
  void removeCurrent();
  void restoreRemoved();
  void duplicateCurrent();
  void moveCurrent(int delta);
  void updateOnAir();
  void showAddMenu();
  void focusFirstField();
  void send(const QJsonObject& body, EngineClient::Reply onDone = {});

  QString cursorId() const { return rundown_.value(QStringLiteral("cursor")).toString(); }
  QJsonObject cursorItem() const { return model_.item(cursorId()); }
  QJsonObject scene(const QString& id) const;
  QList<QPair<QString, QString>> fieldRows(const QJsonObject& item) const;  // id e título de cada campo, pela ordem da cena
  bool inTextField() const;

  EngineClient* client_;
  QString workspace_, settingsFile_;
  QJsonArray scenes_;
  QJsonObject rundown_;

  // Barra de cima
  QPushButton* projectButton_ = nullptr;
  QLabel* infoLabel_ = nullptr;
  QPushButton* clearButton_ = nullptr;

  // Monitores
  MonitorView* previewView_ = nullptr;
  MonitorView* programView_ = nullptr;
  MonitorSource source_;
  QPushButton* takeButton_ = nullptr;
  QPushButton* outButton_ = nullptr;

  // Alinhamento
  RundownModel model_;
  RundownFilter filter_;
  RundownView* list_ = nullptr;
  QLineEdit* search_ = nullptr;
  QPushButton* addButton_ = nullptr;
  QLabel* listHint_ = nullptr;
  bool syncing_ = false;       // a seleção está a ser acertada pelo que o motor disse, não pelo operador
  QString focusWhenShown_;     // o item acabado de criar: quando chegar, o cursor vai para o primeiro campo

  // Item
  QLabel* itemTitle_ = nullptr;
  QLabel* itemHint_ = nullptr;
  QWidget* itemBody_ = nullptr;
  QVBoxLayout* fieldsLayout_ = nullptr;
  QMap<QString, QLineEdit*> fieldEdits_;
  QStringList fieldOrder_;
  QLineEdit* nameEdit_ = nullptr;
  QSpinBox* layerSpin_ = nullptr;
  QComboBox* keyCombo_ = nullptr;
  QDoubleSpinBox* durationSpin_ = nullptr;
  QPushButton* updateButton_ = nullptr;
  QString shownItem_, shownFields_;  // o item que o painel mostra e os campos (ids e títulos) com que foi montado
  QSet<QString> dirtyFields_;  // campos escritos que ainda não seguiram para o motor
  QTimer editTimer_;

  // No ar agora
  QVBoxLayout* onAirLayout_ = nullptr;
  QLabel* freeLayers_ = nullptr;
  QString onAirSignature_;
  QMap<int, QLabel*> countdowns_;
  QMap<int, qint64> remainingAtReceipt_;
  QElapsedTimer sinceRundown_;

  QTimer monitorTimer_, countdownTimer_;
};
