#pragma once

#include <QImage>
#include <QList>
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QNetworkAccessManager>
#include <QObject>
#include <QTimer>
#include <QWebSocket>

#include <functional>

// A ligação do Studio ao motor: comandos por HTTP, estado por WebSocket. Volta a ligar-se sozinha.
class EngineClient : public QObject {
  Q_OBJECT
 public:
  explicit EngineClient(int port = 5700, QObject* parent = nullptr);

  // Quanto se espera pela resposta a um pedido, em milissegundos. Aplicar saídas pode abrir uma placa SDI,
  // o que demora segundos; os outros pedidos respondem logo.
  static int timeoutFor(const QString& path);

  int port() const { return port_; }
  bool connected() const { return connected_; }
  QJsonObject state() const { return state_; }
  QJsonObject rundown() const { return rundown_; }  // o alinhamento aberto, como o motor o enviou da última vez

  // Pedidos ao alinhamento (POST /api/rundown) e aos projetos (POST /api/projects). Saem pela ordem em que são
  // feitos, cada um depois da resposta do anterior: escrever um texto e carregar logo em Espaço não troca a ordem.
  // `onDone` recebe a resposta quando o pedido corre bem; se for recusado sai requestFailed com o motivo.
  using Reply = std::function<void(const QJsonObject&)>;
  void rundownCommand(const QJsonObject& body, Reply onDone = {});
  void projectsCommand(const QJsonObject& body, Reply onDone = {});
  int pendingCommands() const { return static_cast<int>(queue_.size()) + (sending_ ? 1 : 0); }
  void requestRundown();
  void requestProjects();

  // O editor de cenas.
  // Lê uma cena tal como está gravada (GET /api/scene). Uma cena que não exista sai por requestFailed.
  void requestScene(const QString& id, Reply onDone);
  // Os presets que se podem escolher para uma cena nova (GET /api/presets).
  void requestPresets(Reply onDone);
  // Importar um vídeo para HAP Alpha na pasta da cena (POST /api/media) e ver como vão as importações (GET /api/media).
  void importMedia(const QString& scene, const QString& file, Reply onDone);
  void requestMedia(Reply onDone);
  // Criar, gravar, duplicar e apagar cenas (POST /api/scenes): vai na mesma fila dos outros pedidos.
  void sceneCommand(const QJsonObject& body, Reply onDone = {});
  // Mostra um rascunho no palco (POST /api/editor). Só segue um pedido de cada vez: se chegarem vários
  // enquanto o motor responde, só o último conta, que é o que interessa a quem está a arrastar um elemento.
  // Uma cena recusada não vai para os avisos: `onRefused` recebe o motivo, para o editor o mostrar no sítio.
  using Refusal = std::function<void(const QString&)>;
  void editorShow(const QJsonObject& body, Reply onDone = {}, Refusal onRefused = {});
  void editorClear();
  bool editorIdle() const { return !editorBusy_ && !editorNext_.waiting; }  // nenhum rascunho à espera de resposta

  void play(const QString& scene, int layer, const QMap<QString, QString>& fields);  // layer 0 = a da cena
  void stop(int layer);
  void clearAll();
  void setOutputs(const QJsonArray& outputs);
  void shutdown();
  void requestScenes();
  void requestDisplays();
  void requestSdi();      // as placas SDI que o motor vê
  void requestLinks();    // o estado dos leitores OSC, RossTalk e tally
  void requestData();     // o estado das fontes de dados
  void requestMos();      // o estado do dispositivo MOS (redação)
  void reloadMos();       // o motor volta a ler mos.json
  void requestInput();    // a entrada SDI de fundo dos monitores e as placas que a podem dar
  void openInput(int device, qint64 persistentId);  // abre essa entrada; falhar aparece em requestFailed
  void closeInput();
  void reloadLinks();     // o motor volta a ler ligacoes.json
  void reloadData();      // o motor volta a ler fontes.json
  void requestOutputs();  // as saídas tal como foram pedidas (com o keyer e a fila das placas)
  void requestProgram(int width);  // falha em silêncio: é pedida várias vezes por segundo
  void requestScope(const QString& mode, int width);  // waveform, parade ou vector; também em silêncio

 Q_SIGNALS:
  void connectedChanged(bool connected);
  void stateChanged(const QJsonObject& state);
  void rundownChanged(const QJsonObject& rundown);
  void projectsReceived(const QJsonObject& projects);
  void commandsIdle();  // o último pedido ao alinhamento ou aos projetos já teve resposta
  void scenesReceived(const QJsonArray& scenes);
  void displaysReceived(const QJsonArray& displays);
  void sdiReceived(const QJsonObject& sdi);
  void linksReceived(const QJsonObject& links);
  void dataReceived(const QJsonObject& data);
  void mosReceived(const QJsonObject& mos);
  void inputReceived(const QJsonObject& input);
  void outputsReceived(const QJsonArray& outputs);
  void programReceived(const QImage& image);
  void scopeReceived(const QImage& image);
  void outputsApplied();
  void requestFailed(const QString& message);

 private:
  QNetworkReply* send(const QString& path, const QJsonObject* body);
  void watch(QNetworkReply* reply, std::function<void(const QByteArray&)> onSuccess, bool quiet = false);
  void setConnected(bool connected);
  void openSocket();
  void sendNext();
  void sendEditor();
  void acceptRundown(const QJsonObject& rundown);

  struct Queued {
    QString path;
    QJsonObject body;
    Reply onDone;
  };
  QList<Queued> queue_;
  bool sending_ = false;

  struct EditorRequest {
    QJsonObject body;
    Reply onDone;
    Refusal onRefused;
    bool waiting = false;
  };
  EditorRequest editorNext_;  // o rascunho que segue quando o motor responder ao anterior
  bool editorBusy_ = false;

  int port_;
  QNetworkAccessManager http_;
  QWebSocket socket_;
  QTimer reconnect_;
  bool connected_ = false;
  bool programPending_ = false;
  bool scopePending_ = false;
  QJsonObject state_, rundown_;
  qint64 rundownRevision_ = -1;  // a do alinhamento que se tem; -1 enquanto não chegou nenhum deste motor
};
