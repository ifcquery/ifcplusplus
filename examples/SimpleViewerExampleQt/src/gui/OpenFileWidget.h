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

#include <functional>
#include <QElapsedTimer>
#include <QSettings>
#include <QStringList>
#include <QWidget>
#include <ifcpp/model/StatusCallback.h>

class IfcPlusPlusSystem;
class ModelLoader;
class QComboBox;
class QPlainTextEdit;
class QPushButton;
class QSplitter;

//\brief Class OpenFileWidget: selects and loads IFC files, and shows the messages
class OpenFileWidget : public QWidget
{
	Q_OBJECT

public:
	explicit OpenFileWidget( IfcPlusPlusSystem* system, QWidget* parent = nullptr );
	~OpenFileWidget() override;

	//\brief Starts to load a file. If there is no error, signalFileLoaded is emitted at the end
	void loadIfcFile( const QString& path );

	//\brief This function is called before the current model is replaced by another one. Nothing is loaded if it returns false
	void setCheckBeforeLoading( const std::function<bool()>& check ) { m_check_before_loading = check; }

signals:
	void signalProgressValue( double progress );		// 0...1
	void signalFileLoaded();

protected:
	void paintEvent( QPaintEvent* event ) override;

private:
	void slotChooseFile();
	void slotLoadButtonClicked();
	void slotLoadingFinished();
	void showMessage( StatusCallback::MessageType type, const QString& text );
	void setRecentFiles( const QStringList& files );

	IfcPlusPlusSystem*	m_system;
	QSettings			m_settings;
	QStringList			m_recent_files;
	QComboBox*			m_combo_recent_files;
	QPushButton*		m_button_choose_file;
	QPushButton*		m_button_load;
	QPlainTextEdit*		m_text_messages;
	QSplitter*			m_splitter;
	ModelLoader*		m_loader = nullptr;		// null if no file is loaded at the moment
	QElapsedTimer		m_loading_time;
	std::function<bool()>	m_check_before_loading;
};
