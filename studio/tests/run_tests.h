#pragma once

// Corre uma classe de testes. Com SMARTCG_TEST_LOG=<prefixo> no ambiente, o relatório de cada classe fica em
// <prefixo>.<Classe>.txt: um executável com várias classes escreveria todas por cima do mesmo ficheiro com -o.

#include <QByteArray>
#include <QStringList>
#include <QtTest>

template <class Test>
int runTests(int argc, char** argv) {
  Test test;
  const QByteArray prefix = qgetenv("SMARTCG_TEST_LOG");
  if (prefix.isEmpty()) return QTest::qExec(&test, argc, argv);
  QStringList arguments;
  for (int i = 0; i < argc; i++) arguments.append(QString::fromLocal8Bit(argv[i]));
  arguments.append(QStringLiteral("-o"));
  arguments.append(QStringLiteral("%1.%2.txt,txt").arg(QString::fromLocal8Bit(prefix), QString::fromLatin1(Test::staticMetaObject.className())));
  return QTest::qExec(&test, arguments);
}
