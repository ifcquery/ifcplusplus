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

class IfcPlusPlusSystem;
class OpenFileWidget;
class SettingsWidget;
class ViewerWidget;
class QLabel;
class QPushButton;
class QToolButton;

//\brief Class MainWindow: contains the 3D view, the tree with all objects, and the attributes of the selected object
class MainWindow : public QMainWindow
{
	Q_OBJECT

public:
	explicit MainWindow( IfcPlusPlusSystem* system, QWidget* parent = nullptr );

	OpenFileWidget* getOpenFileWidget() { return m_open_file_widget; }

protected:
	void closeEvent( QCloseEvent* event ) override;

private:
	QWidget* createSideWidgets();
	QWidget* createViewerWidgets();
	void createActions();
	void createStatusBar();
	QToolButton* createToolButton( const QString& object_name, const QString& icon_path, const QString& status_tip );
	void setOpenFileWidgetVisible( bool visible );
	void slotFileLoaded();
	bool saveModel();
	bool confirmDiscardChanges();
	void updateModifiedState();

	IfcPlusPlusSystem*	m_system;
	QSettings			m_settings;
	ViewerWidget*		m_viewer_widget;
	SettingsWidget*		m_settings_widget;
	OpenFileWidget*		m_open_file_widget;
	QPushButton*		m_button_toggle_open_file;
	QLabel*				m_label_about;
	QLabel*				m_label_error;
	bool				m_is_attribute_changed = false;		// since the model has been loaded or saved
};
