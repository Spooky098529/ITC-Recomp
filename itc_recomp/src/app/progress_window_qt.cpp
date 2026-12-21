// The progress window (progress_window.h) in Qt 6 Widgets: itcprogress.so,
// which progress_window_linux.cpp loads.

#include <QApplication>
#include <QDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

#include "app/progress_window.h"

extern "C" __attribute__((visibility("default"))) int ItcShowProgressWindow(
    const app::ProgressWindow* window) {
  int argc = 1;
  char name[] = "itc";
  char* argv[] = {name, nullptr};
  QApplication qt(argc, argv);
  QDialog dialog;
  dialog.setWindowTitle(window->title);
  auto* layout = new QVBoxLayout(&dialog);
  layout->addWidget(new QLabel(window->text));
  auto* bar = new QProgressBar;
  bar->setRange(0, 1000);
  bar->setMinimumWidth(340);
  layout->addWidget(bar);
  auto* skip = new QPushButton("Skip for now");
  skip->setAutoDefault(false);
  auto* bottom = new QHBoxLayout;
  bottom->addStretch();
  bottom->addWidget(skip);
  layout->addLayout(bottom);
  layout->setSizeConstraint(QLayout::SetFixedSize);
  QObject::connect(skip, &QPushButton::clicked, &dialog, &QDialog::reject);
  QTimer timer;
  QObject::connect(&timer, &QTimer::timeout, &dialog, [&] {
    const int now = window->progress(window->user);
    if (now < 0) {
      dialog.accept();
    } else {
      bar->setValue(now);
    }
  });
  timer.start(50);
  return dialog.exec() == QDialog::Accepted ? 1 : 0;
}
