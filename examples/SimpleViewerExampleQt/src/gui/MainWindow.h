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

#pragma once

#include <QMainWindow>
#include <QSettings>

class DropOverlay;
class IfcPlusPlusSystem;
class LogWidget;
class OpenFileWidget;
class SettingsWidget;
class ViewerWidget;
class QLabel;
class QMimeData;
class QToolButton;

//\brief Class MainWindow: contains the 3D view, the tree with all objects, and the attributes of the selected object. IFC files can be dropped into the 3D view
class MainWindow : public QMainWindow
{
	Q_OBJECT

public:
	explicit MainWindow( IfcPlusPlusSystem* system, QWidget* parent = nullptr );

	OpenFileWidget* getOpenFileWidget() { return m_open_file_widget; }

protected:
	void closeEvent( QCloseEvent* event ) override;
	void dragEnterEvent( QDragEnterEvent* event ) override;
	void dragMoveEvent( QDragMoveEvent* event ) override;
	void dragLeaveEvent( QDragLeaveEvent* event ) override;
	void dropEvent( QDropEvent* event ) override;

private:
	QWidget* createSideWidgets();
	void createViewerOverlays();
	void createActions();
	void createStatusBar();
	QToolButton* createToolButton( const QIcon& icon, const QString& status_tip );
	void slotFileLoaded( bool is_appended );
	QStringList getDroppedFiles( const QMimeData* mime_data ) const;

	IfcPlusPlusSystem*	m_system;
	QSettings			m_settings;
	ViewerWidget*		m_viewer_widget;
	SettingsWidget*		m_settings_widget;
	OpenFileWidget*		m_open_file_widget;
	LogWidget*			m_log;
	QToolButton*		m_button_open_file;		// opens and closes the panel for loading files
	QLabel*				m_label_about;
	DropOverlay*		m_drop_overlay;
};
