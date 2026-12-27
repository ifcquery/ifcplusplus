/* -*-c++-*- IfcQuery www.ifcquery.com
*
MIT License

Copyright (c) 2017 Fabian Gerold

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
*/

#include <iostream>
#include <QApplication>
#include <QStyleHints>
#include "gui/MainWindow.h"
#include "gui/OpenFileWidget.h"
#include "IfcPlusPlusSystem.h"

//\brief An exception in an event handler does not stop the application
class IfcPlusPlusApplication : public QApplication
{
public:
	using QApplication::QApplication;

	bool notify( QObject* receiver, QEvent* event ) override
	{
		try
		{
			return QApplication::notify( receiver, event );
		}
		catch( const std::exception& e )
		{
			std::cerr << "IfcPlusPlusApplication: exception occurred: " << e.what() << std::endl;
			return false;
		}
	}
};

//\brief The paths of IFC files can be given as arguments
int main( int argc, char* argv[] )
{
	IfcPlusPlusApplication app( argc, argv );
#if QT_VERSION >= QT_VERSION_CHECK( 6, 8, 0 )
	// styles.css contains only light colors. Without this line, text is white on light background if Windows uses the dark mode
	app.styleHints()->setColorScheme( Qt::ColorScheme::Light );
#endif
	IfcPlusPlusSystem system;
	MainWindow window( &system );
	window.show();

	const QStringList arguments = QCoreApplication::arguments();
	if( arguments.size() > 1 )
	{
		window.getOpenFileWidget()->loadIfcFiles( arguments.mid( 1 ), false );
	}
	return app.exec();
}
