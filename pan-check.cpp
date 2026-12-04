#include <QApplication>
#include <QTabWidget>
#include <QMouseEvent>
#include <cstdio>
#include <analitzagui/plotsview2d.h>
#include <analitzaplot/plotsmodel.h>
int main(int argc,char**argv){
 QApplication app(argc,argv); Analitza::PlotsModel model; QTabWidget tabs; tabs.addTab(new QWidget(&tabs), "Calculator"); Analitza::PlotsView2D view(&tabs); tabs.addTab(&view,"2D"); tabs.resize(800,600); tabs.show();
 view.setModel(&model); view.resize(600,400);view.show();app.processEvents();
 if(qEnvironmentVariableIsSet("KALGEBRA_START_2D") && tabs.currentWidget()!=&view)return 4;
 auto send=[&](QEvent::Type type,QPointF pos,Qt::MouseButton button,Qt::MouseButtons buttons,Qt::KeyboardModifiers mods){QMouseEvent e(type,pos,pos,button,buttons,mods); QApplication::sendEvent(&view,&e);};
 auto check=[&](Qt::MouseButton button,Qt::KeyboardModifiers mods,bool pan){
  view.resetViewport(); const auto before=view.currentViewport();
  send(QEvent::MouseButtonPress,{200,150},button,button,mods);
  send(QEvent::MouseMove,{260,200},Qt::NoButton,button,mods);
  const auto during=view.currentViewport();
  const bool dragCursorOk = view.cursor().shape() == (pan ? Qt::ClosedHandCursor : Qt::CrossCursor);
  send(QEvent::MouseButtonRelease,{260,200},button,Qt::NoButton,mods);
  const auto after=view.currentViewport();
  if(!dragCursorOk || view.cursor().shape()!=Qt::OpenHandCursor)return false;
  return pan ? (during!=before && during.size()==before.size()) : (during==before && after.width()<before.width());
 };
 if(!check(Qt::LeftButton,Qt::NoModifier,true))return 1;
 if(!check(Qt::LeftButton,Qt::ControlModifier,false))return 2;
 if(!check(Qt::MiddleButton,Qt::NoModifier,true))return 3;
 puts("PASS: mouse actions and open/closed hand and selection cross cursors");
}
