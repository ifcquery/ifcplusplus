/* -*-c++-*- IfcQuery www.ifcquery.com
*
MIT License

Copyright (c) 2024 Fabian Gerold

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
*/

#pragma once

#include <atomic>
#include <memory>
#include <vector>
#include <QString>
#include <QThread>
#include <ifcpp/geometry/GeometrySettings.h>
#include <ifcpp/model/StatusCallback.h>
#include "ViewerModel.h"

/*\brief Class ModelLoader: loads an IFC file and creates its 3D scene in a separate thread, so that the user interface remains usable.
  The result is available after the signal QThread::finished.
*/
class ModelLoader : public QThread
{
	Q_OBJECT

public:
	/*
	  \param[in] path IFC file, also compressed (*.ifczip)
	  \param[in] settings Settings for the geometry. They are copied, so they can be changed while the model is loaded
	  \param[in] previous_models These models are deleted first, to use less memory
	*/
	ModelLoader( const QString& path, const GeometrySettings& settings, std::vector<std::unique_ptr<ViewerModel> > previous_models, QObject* parent );
	~ModelLoader() override;

	//\brief Stops loading as soon as possible. There is no result in this case
	void cancel() { m_canceled = true; }
	bool isCanceled() const { return m_canceled; }

	//\brief The loaded model. It is null if loading has been canceled, or after an error
	std::unique_ptr<ViewerModel> takeModel() { return std::move( m_model ); }

signals:
	void signalMessage( StatusCallback::MessageType type, const QString& text );
	void signalProgressValue( double progress );		// 0...1

protected:
	void run() override;

private:
	std::unique_ptr<ViewerModel> loadModel();
	void setCallbacks( StatusCallback& target );
	void handleMessage( const StatusCallback::Message& message );

	const QString						m_path;
	const shared_ptr<GeometrySettings>	m_settings;
	std::vector<std::unique_ptr<ViewerModel> >	m_previous_models;
	std::unique_ptr<ViewerModel>		m_model;
	std::atomic<bool>					m_canceled{ false };
};
